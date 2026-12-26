"""Generate an opt-in nftables policy for a dedicated Linux network namespace.
Prints rules only. No shell, sudo, system changes or configuration credentials.
"""

import argparse
from ipaddress import ip_address


def policy(server, port, proto):
    if "%" in server or proto not in ("tcp", "udp") or not 1 <= port <= 65535:
        raise ValueError("invalid endpoint")
    addr = ip_address(server)
    if addr.is_loopback or addr.is_unspecified or addr.is_multicast:
        raise ValueError("use a unicast server IP")
    family = "ip6" if addr.version == 6 else "ip"
    return f"""create table inet cybernet_guard
add chain inet cybernet_guard outbound {{ type filter hook output priority filter; policy drop; }}
add rule inet cybernet_guard outbound oifname "lo" accept
add rule inet cybernet_guard outbound oifname "hn0" accept
add rule inet cybernet_guard outbound {family} daddr {addr} {proto} dport {port} accept
"""


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("server_ip")
    cli.add_argument("port", type=int)
    cli.add_argument("protocol", choices=["tcp", "udp"])
    args = cli.parse_args()
    print(policy(args.server_ip, args.port, args.protocol), end="")
