// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for the tables generated from PeaZip's sources
// (core/PeaZipConfSchema, core/DefaultTexts)
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/DefaultTexts.h"
#include "core/FileTypeTable.h"
#include "core/PeaZipConfSchema.h"

#include <QTest>

#include <algorithm>

using namespace ceazip::core;

namespace {

const PeaZipConfGroup *groupWith(std::string_view name)
{
    for (const PeaZipConfGroup &group : peazipConfGroups()) {
        if (std::find(group.names.begin(), group.names.end(), name) != group.names.end())
            return &group;
    }
    return nullptr;
}

} // namespace

class TestGeneratedTables : public QObject
{
    Q_OBJECT

private slots:
    void groupCount() { QCOMPARE(peazipConfGroups().size(), std::size_t(243)); }

    void firstGroupIsLanguage()
    {
        const PeaZipConfGroup &first = peazipConfGroups().front();
        QCOMPARE(first.label, std::string_view("[language]"));
        QVERIFY(!first.blankBefore);
        QCOMPARE(first.names.size(), std::size_t(1));
        QCOMPARE(first.names.front(), std::string_view("lang_file"));
    }

    void otherGroupsFollowABlankLine()
    {
        for (const PeaZipConfGroup &group : peazipConfGroups().subspan(1)) {
            QVERIFY2(group.blankBefore, group.label.data());
            QVERIFY2(!group.names.empty(), group.label.data());
            QVERIFY2(group.label.starts_with('['), group.label.data());
        }
    }

    void knownGroups()
    {
        const PeaZipConfGroup *overwrite = groupWith("extopt7z");
        QVERIFY(overwrite);
        QCOMPARE(overwrite->label, std::string_view("[overwrite / skip policy using 7z binary]"));
        QCOMPARE(overwrite->names.size(), std::size_t(1));

        const PeaZipConfGroup *history = groupWith("savehistory");
        QVERIFY(history);
        QCOMPARE(history->label, std::string_view("[save history of recent archives]"));
        QCOMPARE(history->names.size(), std::size_t(9));
        QCOMPARE(history->names[1], std::string_view("srec1"));
        QCOMPARE(history->names[8], std::string_view("srec8"));

        QCOMPARE(groupWith("indir")->label,
                 std::string_view("[Initial dir for file/archive browser]"));
    }

    void unusedGroupsHaveDistinctNames()
    {
        QCOMPARE(groupWith("unused1")->label, std::string_view("[UNUSED]"));
        QCOMPARE(groupWith("unused2")->label, std::string_view("[UNUSED]"));
        QCOMPARE(groupWith("unused3")->label, std::string_view("[UNUSED]"));
    }

    void namesAreUnique()
    {
        std::vector<std::string_view> all(peazipConfThemeNames().begin(),
                                          peazipConfThemeNames().end());
        for (const PeaZipConfGroup &group : peazipConfGroups())
            all.insert(all.end(), group.names.begin(), group.names.end());
        std::sort(all.begin(), all.end());
        const auto duplicate = std::adjacent_find(all.begin(), all.end());
        QVERIFY2(duplicate == all.end(),
                 duplicate == all.end() ? "" : std::string(*duplicate).c_str());
    }

    void lastGroup()
    {
        const PeaZipConfGroup &last = peazipConfGroups().back();
        QCOMPARE(last.names.size(), std::size_t(1));
        QCOMPARE(last.names.front(), std::string_view("algo_7zenc"));
    }

    void themeNames()
    {
        const auto names = peazipConfThemeNames();
        QCOMPARE(names.size(), std::size_t(12));
        QCOMPARE(names.front(), std::string_view("theme_path"));
        QCOMPARE(names[1], std::string_view("graphicsfolder"));
        QCOMPARE(names.back(), std::string_view("temperature"));
    }

    void textCount()
    {
        // 1273 strings in peach.pas and 116 in unitgwrap.pas at a0fcc32.
        QCOMPARE(defaultTexts().size(), std::size_t(1389));
    }

    void knownTexts()
    {
        QCOMPARE(defaultText(u"txt_11_0_good"), QStringLiteral("Good"));
        // Pascal's doubled quote becomes one.
        QVERIFY(defaultText(u"txt_11_2_funexp").contains(QStringLiteral("app's function")));
        // From unitgwrap.pas, the task window's group.
        QCOMPARE(defaultText(u"txt_6_5_abort", kTaskWindowGroup), QStringLiteral("Abort"));
    }

    void sameKeyDiffersByGroup()
    {
        QCOMPARE(defaultText(u"txt_done"), QStringLiteral("Done"));
        QCOMPARE(defaultText(u"txt_done", kMainGroup), QStringLiteral("Done"));
        QCOMPARE(defaultText(u"txt_done", kTaskWindowGroup), QStringLiteral("Done:"));
        QVERIFY(defaultText(u"txt_11_0_good", kTaskWindowGroup).isEmpty());
    }

    void groupsInSourceOrder()
    {
        QCOMPARE(defaultTexts().front().group, kMainGroup);
        QCOMPARE(defaultTexts().back().group, kTaskWindowGroup);
    }

    void unknownText() { QVERIFY(defaultText(u"txt_no_such_key").isEmpty()); }

    void keysAreUniqueWithinGroups()
    {
        std::vector<std::pair<std::string_view, std::string_view>> keys;
        for (const DefaultText &text : defaultTexts())
            keys.emplace_back(text.group, text.key);
        std::sort(keys.begin(), keys.end());
        const auto duplicate = std::adjacent_find(keys.begin(), keys.end());
        QVERIFY2(duplicate == keys.end(),
                 duplicate == keys.end() ? "" : std::string(duplicate->second).c_str());
    }

    void fileTypeSpotChecks()
    {
        auto codeOf = [](std::string_view extension) {
            for (const FileTypeEntry &entry : fileTypeTable()) {
                if (entry.extension == extension)
                    return entry.code;
            }
            return -2;
        };
        QCOMPARE(codeOf(".7z"), 0);
        QCOMPARE(codeOf(".cbr"), 13);
        QCOMPARE(codeOf(".tgz"), 2);
        // Spread over several source lines in testext.
        QCOMPARE(codeOf(".vsix"), 128);
        QCOMPARE(codeOf(".iso"), 200);
        QCOMPARE(codeOf(".docx"), 502);
        QCOMPARE(codeOf(".zst"), 5002);
        QCOMPARE(codeOf(".pea"), 10001);
        // Special cases are handled in code, not in the table.
        QCOMPARE(codeOf(".00"), -2);
        QCOMPARE(codeOf(""), -2);
    }

    void fileTypesAreLowerCaseAndUnique()
    {
        std::vector<std::string_view> extensions;
        for (const FileTypeEntry &entry : fileTypeTable()) {
            QVERIFY2(entry.extension.starts_with('.'), entry.extension.data());
            for (char c : entry.extension)
                QVERIFY2(!(c >= 'A' && c <= 'Z'), entry.extension.data());
            extensions.push_back(entry.extension);
        }
        // 239 extensions in testext at a0fcc32, besides ".00", "" and "[Content]".
        QCOMPARE(extensions.size(), std::size_t(239));
        std::sort(extensions.begin(), extensions.end());
        QVERIFY(std::adjacent_find(extensions.begin(), extensions.end()) == extensions.end());
    }
};

QTEST_GUILESS_MAIN(TestGeneratedTables)
#include "tst_generatedtables.moc"
