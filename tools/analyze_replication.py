"""Read UE Network Profiler v14 captures and summarize recorded socket traffic."""
import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path
import struct


def analyze(path, server_port=17777):
    data = Path(path).read_bytes()
    pos = 0

    def read(fmt):
        nonlocal pos
        values = struct.unpack_from("<" + fmt, data, pos)
        pos += struct.calcsize("<" + fmt)
        return values[0] if len(values) == 1 else values

    def packed():
        value = 0
        for offset in range(0, 35, 7):
            byte = read("B")
            value |= (byte >> 1) << offset
            if not byte & 1:
                return value
        raise ValueError("Invalid packed uint32")

    def string():
        nonlocal pos
        size = read("i")
        if size < 0 or pos + size > len(data):
            raise ValueError("Invalid ANSI string length")
        value = data[pos:pos + size].decode("ascii", errors="replace")
        pos += size
        return value

    def bit_array():
        size = packed()
        for _ in range((size + 31) // 32):
            packed()

    if read("II") != (0x1DBF348C, 14):
        raise ValueError("Expected UE Network Profiler version 14")
    tag, game, url = string(), string(), string()
    names, addresses, times = [], [], []
    connection = None
    sockets = defaultdict(lambda: Counter(bytes=0, packets=0))
    actors = Counter()
    properties = Counter()
    token_counts = Counter()
    while pos < len(data):
        token = read("B")
        token_counts[token] += 1
        if token == 0:
            times.append(read("f"))
            connection = None
        elif token == 1:
            socket = names[packed()]
            sent, packet_id, bunch, ack, padding = read("HHHHH")
            row = sockets[(socket, connection)]
            row["bytes"] += sent
            row["packets"] += 1
        elif token == 2:
            read("H")
            packed()
            read("HH")
        elif token == 3:
            for _ in range(5):
                packed()
        elif token == 4:
            read("B")
            actor = names[packed()]
            read("f")
            actors[actor] += 1
        elif token in (5, 10, 13, 14):
            name = names[packed()]
            bits = read("H")
            if token == 5:
                properties[name] += bits
        elif token == 6:
            if pos != len(data):
                raise ValueError("Data after end marker")
            break
        elif token == 7:
            packed()
            packed()
        elif token == 8:
            size = read("H")
            pos += size
        elif token in (9, 11, 15):
            read("H")
        elif token == 12:
            read("HH")
        elif token == 16:
            connection = addresses[packed()]
        elif token == 17:
            names.append(string())
        elif token == 18:
            addresses.append(string())
        elif token == 19:
            # Property-comparison export data is optional and disabled in these captures.
            raise ValueError("Property comparison tracking not supported")
        elif token == 20:
            packed()
            read("B")
            bit_array()
        else:
            raise ValueError(f"Unknown token {token} at offset {pos - 1}")
    if not token_counts[6] or len(times) < 2 or times[-1] <= times[0]:
        raise ValueError("Incomplete capture")
    duration = times[-1] - times[0]
    if any(peer is None for _, peer in sockets):
        raise ValueError("Socket traffic without a recorded destination")
    server_rows = [counts for (_, peer), counts in sockets.items()
                   if int(peer.rsplit(":", 1)[1]) != server_port]
    server_bytes = sum(row["bytes"] for row in server_rows)
    server_packets = sum(row["packets"] for row in server_rows)
    return {
        "file": Path(path).name,
        "game": game,
        "url": url,
        "duration_s": duration,
        "frame_count": len(times),
        "socket_traffic": [
            dict(socket=socket, peer=peer, **counts)
            for (socket, peer), counts in sockets.items()
        ],
        "actor_replication_calls": dict(actors.most_common()),
        "property_bits": dict(properties.most_common()),
        "server_bytes": server_bytes,
        "server_kib_s": server_bytes / duration / 1024,
        "server_packets": server_packets,
        "token_counts": dict(token_counts),
    }


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profiles", nargs="+", type=Path)
    parser.add_argument("--server-port", type=int, default=17777,
                        help="Listen Server port in a two-player, one-process PIE capture")
    args = parser.parse_args()
    print(json.dumps([analyze(path, args.server_port) for path in args.profiles], indent=2))
