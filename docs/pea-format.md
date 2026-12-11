# The PEA format, as PeaZip writes it

Notes for CeaZip's PEA reader, taken from PeaZip's `pea.pas` and
`pea_utils.pas` (revision a0fcc32, file format 1.6) and checked against
archives made by PeaZip's own `pea` 10.x. Integers are little-endian.

## Volumes

An archive is one file, `name.pea`, or volumes `name.000001.pea`,
`name.000002.pea`, ... Each volume ends with a *volume tag*: the volume
check algorithm (archive header byte 3) over that volume's bytes before the
tag. Without the tags, the volumes joined make one byte stream.

## Stream

| Bytes | Field |
|---|---|
| 10 | Archive header: `EA`, version 1, revision (6), volume check algorithm, 0 (ECC, unused), creating system, time encoding (`10` Windows DOS date and time, `30` Unix time), name encoding (`01`: the system's own; UTF-8 on Linux), CPU, iteration multiplier (encryption) |
| 10 | Stream header: `00 00 'P' 'O' 'D' 00`, compression (0-3), 0 (ECC, unused), stream check algorithm, object check algorithm |
| 16 or more | Crypto subheaders, only for encrypted streams (`EAX`... codes `0x30`-`0x4F`) |
| 4 | Compression buffer size, 1,048,576, only if compression is not 0 |
| ... | Objects |
| 2 + 4 | `00 00` then the trigger `'E' 'O' 'A' 00`: end of archive |
| n | Stream tag (n = the stream algorithm's size; 0 for NOALGO) |

Compression: 0 none (`PCOMPRESS0`), 1, 2, 3 = zlib levels 3, 6, 9.

### Object

| Bytes | Field |
|---|---|
| 2 | Name size (0 = trigger, see above) |
| n | Name: absolute, in the creating system's form (`/home/u/dir/`, `C:\dir\`); folders end with the separator |
| 4 | Modification time, as the archive header says (Unix time on Linux) |
| 4 | Attributes, DOS bits: `0x10` folder, `0x20` archive |
| 8 | Size (files only: folders go straight to the object tag) |
| ... | Data (files with size > 0) |
| n | Object tag (object algorithm's size; absent for NOALGO) |

Data without compression is the file's bytes. With compression, a 4-byte
*compsize*, then for each block of `min(remaining, buffer size)` bytes:
compsize bytes (zlib stream if compsize < block size, else the block
stored), followed by the next block's compsize; after the last block that
field holds the last block's size.

### What the tags cover

- **Volume tag:** the volume's bytes before its tag.
- **Object tag:** name size, name, time, attributes, size, first compsize,
  then each block's *uncompressed* bytes and the 4-byte field after it.
- **Stream tag** (not encrypted): the archive and stream headers, the
  buffer size field, every byte of every object as stored (compressed
  blocks with their fields, object tags included), and the trigger.

### Algorithms

| Code | Name | Tag size | Notes |
|---|---|---|---|
| `00` | NOALGO | 0 | |
| `01` | ADLER32 | 4 | |
| `02` | CRC32 | 4 | |
| `03` | CRC64 | 8 | CRC-64/WE: polynomial `42F0E1EBA9EA3693`, not reflected, init and final XOR all ones; stored low 32 bits first |
| `10` | MD5 | 16 | |
| `11` | RIPEMD160 | 20 | |
| `12` | SHA1 | 20 | |
| `13` | SHA256 | 32 | |
| `14` | SHA512 | 64 | |
| `15` | WHIRLPOOL | 64 | |
| `16` | SHA3_256 | 32 | |
| `17` | SHA3_512 | 64 | |
| `18` | BLAKE2S | 32 | 256-bit, unkeyed |
| `19` | BLAKE2B | 64 | 512-bit, unkeyed |
| `30`-`33` | HMAC, EAX, TF, SP | 16 | Stream only; encrypted, see below |
| `41`-`43` | EAX256, TF256, SP256 | 16 | Stream only; encrypted |
| `44`-`4C` | TRIATS, TRITSA, TRISAT, SRIATS, SRITSA, SRISAT, HRIATS, HRITSA, HRISAT | 48 | Stream only; encrypted with three ciphers |

## Encryption

From `pea.pas` (`unpea`, `init_AE256_control_algo`, `update_control_algo`,
`finish_control_algo`, `authenticate_stream`) and the key schedules in
Wolfgang Ehrhardt's and Giorgio Tani's `fcrypta`, `fcryptt`, `fcrypts`,
`fcaes256`, `fctf256` and `fcsp256` (zlib license).

**Crypto subheader** (16 bytes, one per cipher, after the stream header):
2 bytes (not read), a 12-byte salt, and a 2-byte password verifier
(little-endian). Cascades have three, in the order the name gives (TRI**ATS**:
AES, Twofish, Serpent); only the last one holds a verifier, the XOR of the
three ciphers' verifiers.

**Key material:** the password's bytes (UTF-8), then the first 22 bytes of
the archive (archive and stream headers and the first subheader's first two
bytes), then up to 2048 bytes of the keyfile, if any. The headers are
checked this way only: they are not in any tag.

**Key derivation** gives 66 bytes from the key material and the salt: the
cipher key, the EAX nonce (or HMAC key) and the 2-byte verifier.

| Name | Key, nonce | Derivation |
|---|---|---|
| HMAC, EAX | AES-128: 16, 16 | PBKDF2-HMAC-SHA1, 1000 iterations (34 bytes) |
| TF, SP | Twofish-128, Serpent-128: 16, 16 | PBKDF2-HMAC-SHA1, 1000 iterations (34 bytes) |
| EAX256, TF256, SP256 | 256-bit: 32, 32 | PBKDF2-HMAC-Whirlpool, 1000 iterations |
| TRI cascades | 32, 32 | PBKDF2: AES with Whirlpool, *m* × 100,000 + 25,000 iterations; Twofish with SHA-512, + 50,000; Serpent with SHA3-512, + 75,000 |
| SRI cascades | 32, 32 | scrypt (*N*, *r* = 8, *p*) for all three |
| HRI cascades | 32, 32 | AES scrypt (*N*, 8, *p*); Twofish scrypt (*N* / 2, 16, *p*); Serpent PBKDF2-HMAC-SHA3-512 with 75,000 iterations, or 275,000, 575,000, 1,075,000, 2,075,000, 5,075,000, 10,075,000, 25,075,000 for *m* = 1...7 |

*m* is the archive header's iteration multiplier, a byte: PeaZip offers
0-7 for SRI and HRI cascades and 0, 2, 5, 10, 20, 50, 100 or 250 for TRI
ones. *N* is 64 Ki for *m* = 0, 128 Ki, 256 Ki, 512 Ki for 1-3, 1 Mi for
4-7, and 64 Ki again above 7; *p* is 2, 4, 8 for *m* = 5, 6, 7, else 1.

In a cascade, the second cipher's key material is each byte *b*ᵢ XOR
(*len* + *i*) XOR the name's fifth letter, and the third's *b*ᵢ XOR
(*len* XOR *i*) XOR its sixth letter (*len* the key material's length,
results cut to a byte).

**Encryption:** EAX (OMAC/CMAC, counter mode, no associated data) with
the derived key and nonce; HMAC is AES-128 in counter mode from a zero
counter, authenticated with HMAC-SHA1 over the ciphertext (first 16
bytes). Every stream byte after the subheaders, up to the stream tag, is
encrypted: the buffer size field, the objects and their tags, and the
trigger. A cascade decrypts with the third cipher first (TRIATS: Serpent,
Twofish, AES); before the buffer size field it holds 1 encrypted byte *k*
and *k* encrypted bytes of padding (1-128). Object tags are taken over the
plain bytes.

**Stream tag:** the EAX tag or truncated HMAC (16 bytes), stored plain. A
cascade's is SHA3-384 of its three EAX tags in name order (48 bytes).

## Extraction

PeaZip's `unpea` makes a folder named after the archive (`name`, or
`name - 1`... if taken) and places objects by their path relative to the
first object's parent folder (`extract2dir`). Names that are not absolute,
or contain `..`, are refused. A file whose name is taken gets
`name - 1.ext` (PeaZip's own code makes that `name.ext - 1.ext`).
A file whose folder is not in the archive (a file given after a folder
from elsewhere) keeps its path below the top in CeaZip; PeaZip puts it at
the top, as its `setcurrentdir` into the missing folder fails.

## Raw split files

PeaZip's *split* (`pea RFS`, `rfs_procedure` in `pea.pas`) cuts a file
into `name.001`, `name.002`... (three digits, then `name.1000`...); every
volume but the last has the chosen size, and an exact multiple makes no
empty last volume. Unless the check is `NOALGO`, `name.check` holds
`rfs`, the algorithm's code (the volume check codes above) and each
volume's tag in order, as the volume tags of PEA archives are stored
(`rfs_utils.pas`). *Join* (`pea RFJ`) takes `name.001` and every volume
numbered after it without a gap, checks each against `name.check` when it
is there, and writes the joined file; a wrong tag is reported, and the
file joined is kept.
