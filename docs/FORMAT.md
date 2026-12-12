# CedarDB On-Disk Formats

All multi-byte integers are little-endian. Format versions are explicit. CRC32 detects accidental corruption; it is not cryptographic authentication.

## 1. WAL record

Each WAL record contains a 32-byte header followed by key bytes and value bytes.

| Offset | Width | Type | Meaning |
|---:|---:|---|---|
| 0 | 4 | u32 | Magic `0x43444231` |
| 4 | 2 | u16 | Version `1` |
| 6 | 2 | u16 | Operation: PUT `1`, DELETE `2` |
| 8 | 4 | u32 | Key length |
| 12 | 4 | u32 | Value length |
| 16 | 8 | u64 | Strictly increasing sequence number |
| 24 | 4 | u32 | CRC32 of key bytes concatenated with value bytes |
| 28 | 4 | u32 | CRC32 of header bytes `[0, 28)` |

Payload layout:

```text
+-------------------+---------------------+
| key[key_length]   | value[value_length] |
+-------------------+---------------------+
```

Constraints:
- key length must be non-zero;
- key/value lengths must respect configured limits;
- PUT may have a zero-length value;
- DELETE must have a zero-length value;
- sequence numbers must strictly increase;
- unknown versions and operation codes are corruption.

## 2. Torn tail

A final incomplete header or payload is a torn tail. Writable recovery truncates to the end of the last complete valid record. Read-only recovery leaves the file unchanged and ignores the incomplete suffix. `cedar_verify` reports the incomplete suffix as corruption because it validates the complete file.

A full record with a bad checksum is not silently discarded.

## 3. Logical snapshot

Snapshot header: 24 bytes.

| Offset | Width | Type | Meaning |
|---:|---:|---|---|
| 0 | 8 | u64 | Magic `0x3150414e53444243` |
| 8 | 4 | u32 | Snapshot format version `1` |
| 12 | 8 | u64 | Number of live records |
| 20 | 4 | u32 | CRC32 of header bytes `[0, 20)` |

Each record is encoded as:

```text
u32 key_length
u32 value_length
key bytes
value bytes
u32 crc32(record_header || key || value)
```

Records are emitted in bytewise key order. Snapshot EOF must follow exactly the declared number of records. Snapshot restore checks each record checksum and configured size limits. A snapshot contains only the current live set; it does not contain tombstones or overwritten historical values.

## 4. Typed row codec

The typed row codec is a separate application-level format, not a WAL record.

```text
u16 row_format_version (= 1)
u16 field_count
repeat field_count times:
    u8 field_type
    type-specific payload
```

Field tags:

| Tag | Type | Payload |
|---:|---|---|
| 0 | NULL | none |
| 1 | BOOL | u8, only 0 or 1 |
| 2 | INT64 | 8-byte two's-complement bit pattern |
| 3 | UINT64 | u64 |
| 4 | FLOAT64 | 8-byte IEEE-754 representation on supported platforms |
| 5 | BYTES | u32 length followed by bytes |
| 6 | STRING | u32 length followed by bytes |

Maximum field count is 4096. BYTES and STRING values are borrowed from the input buffer after decode.
