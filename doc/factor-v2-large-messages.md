# FACTOR v2 large-message extension (version 1)

FACTOR permits block-family payloads up to 80,000,000 bytes. A baseline [BIP324](https://bips.dev/324/) packet has a three-byte length field and cannot carry more than 16,777,215 bytes of contents. This transport extension carries a large FACTOR message as multiple authenticated v2 packets. It does not change consensus, message payload serialization, or FACTOR network identity.

## Negotiation and interoperability

Both peers send the exact 10-byte ASCII marker `FACTOR-LB1` in their BIP324 transport version packet. Fragmentation is enabled only after receiving that exact marker; an empty or unknown version packet means baseline v2. Ordinary packets keep their existing encoding and size rules. FACTOR v1 remains the default transport. A v2 peer without the marker cannot carry a full-size FACTOR block; an attempted oversized send is rejected, and no mid-connection downgrade is attempted. Operators should use v1 for broad peer compatibility until the extension has passed network relay review.

## Fragment frame

Each fragment is one BIP324 application packet with the long message type `factfrag` (`0x00`, the ASCII name, then zero padding to 12 bytes). Its payload is:

| Field | Bytes | Rule |
| --- | ---: | --- |
| Original type | 1 | BIP324 short ID 2 (`block`), 3 (`blocktxn`), or 4 (`cmpctblock`) |
| Total payload length | 4 | Unsigned little-endian; greater than 16,777,214 and at most 80,000,000 |
| Offset | 4 | Unsigned little-endian; starts at zero and equals the number of bytes already received |
| Chunk | Up to 1,000,000 | Exactly `min(1,000,000, total - offset)` bytes |

Fragments are strictly consecutive and cannot be interleaved with ordinary application messages. Authenticated decoy packets remain permitted. After the final chunk, the transport presents one ordinary message with its original type and unchanged payload to validation. Invalid marker use, type, size, offset, order, or interleaving terminates the transport.

## Resource bounds and deployment

The existing global large-block receive lease admits at most one requested and one unsolicited large message across peers. A lease starts when an oversized packet length is read or the first valid fragment is authenticated, and stays with the completed message through processing. Partial large receives require progress within 60 seconds and finish within 20 minutes. The global large-block send budget is 160,000,000 serialized bytes. Fragments are encrypted and buffered one at a time; reassembly grows as authenticated bytes arrive. A new marker is required if this frame format changes.

This version is experimental. The production default stays `-v2transport=0` until full-size relay, malformed-peer, mixed-peer, and restart tests pass on FACTOR networks. Explicit opt-in must not be advertised as equivalent to v1 for peers lacking `FACTOR-LB1`.
