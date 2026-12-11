// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: ceazip-pea, CeaZip's PEA tool (PeaZip's pea command line)
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "pea/PeaTool.h"

#include <QCoreApplication>

#include <atomic>
#include <csignal>
#include <cstdio>

namespace {

std::atomic<bool> g_stop{false};

extern "C" void requestStop(int)
{
    g_stop = true;
}

void print(std::FILE *stream, const QString &text)
{
    const QByteArray bytes = text.toLocal8Bit();
    std::fwrite(bytes.constData(), 1, size_t(bytes.size()), stream);
    std::fflush(stream);
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    // Stop (CeaZip's Stop button terminates the task) cleans up first.
    std::signal(SIGTERM, requestStop);
    std::signal(SIGINT, requestStop);
    ceazip::pea::PeaToolIo io;
    io.out = [](const QString &text) { print(stdout, text); };
    io.err = [](const QString &text) { print(stderr, text); };
    io.stopRequested = [] { return g_stop.load(); };
    io.readPassword = [] {
        // One line; the end of line is not part of it.
        QByteArray line;
        for (int c = std::fgetc(stdin); c != EOF && c != '\n'; c = std::fgetc(stdin))
            line += char(c);
        if (line.endsWith('\r'))
            line.chop(1);
        return line;
    };
    return ceazip::pea::runPeaTool(QCoreApplication::arguments().mid(1), io);
}
