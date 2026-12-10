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
| `30`-`33`, `41`-`4C` | HMAC, EAX, TF, SP, EAX256, TF256, SP256, TRIATS, TRITSA, TRISAT, SRIATS, SRITSA, SRISAT, HRIATS, HRITSA, HRISAT | | Stream only; encrypted (step 6b) |

## Extraction

PeaZip's `unpea` makes a folder named after the archive (`name`, or
`name - 1`... if taken) and places objects by their path relative to the
first object's parent folder (`extract2dir`). Names that are not absolute,
or contain `..`, are refused. A file whose name is taken gets
`name - 1.ext` (PeaZip's own code makes that `name.ext - 1.ext`).
A file whose folder is not in the archive (a file given after a folder
from elsewhere) keeps its path below the top in CeaZip; PeaZip puts it at
the top, as its `setcurrentdir` into the missing folder fails.
