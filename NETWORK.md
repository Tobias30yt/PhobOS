# PhobOS networking

PhobOS now uses the native RTL8139 PCI driver and the vendored **lwIP 2.2.1**
TCP/IP stack. Network traffic runs in the guest; no host HTTP proxy is involved.
The upstream sources are unmodified. Version, archive hash and license are
recorded in `port/lwip/upstream.json`; retain the upstream `COPYING` when distributing.

## Build and run

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/build.ps1
```

The existing launcher now adds:

```text
-netdev user,id=net0 -device rtl8139,netdev=net0
```

QEMU user networking provides NAT, DHCP and DNS without administrator access.
Normally the guest receives `10.0.2.15/24`, gateway/host `10.0.2.2` and DNS
`10.0.2.3`. IPv6 uses router advertisements/SLAAC; the QEMU host alias is
`fec0::2`. These are QEMU defaults, not hardcoded guest addresses.
See [QEMU network options](https://www.qemu.org/docs/master/system/invocation.html).

```text
netinfo
netinfo wait
nslookup example.com
nslookup -6 example.com
httpget http://example.com/
httpget https://example.com/
```

`netinfo wait` waits up to 10 seconds for DHCP. Boot itself does not wait for a
lease. Missing hardware leaves the shell usable. `httpget` displays up to
4096 bytes; the Python API returns the full bounded body.

## Desktop browser

Open **Browser** from the dock, enter an `http://` or `https://` address and press Enter.
The toolbar provides back, forward and reload; links can be clicked and page
text can be scrolled. The HTML parser is the vendored Lexbor 3.0.0 project
(`vendor/lexbor-3.0.0`, see its `LICENSE` and `NOTICE`).
See [BROWSER.md](BROWSER.md) for controls, architecture, limits and guest tests.

## Implemented

- Ethernet, ARP, IPv4, ICMP, IPv4 fragmentation/reassembly and IGMP through lwIP.
- IPv6, ICMPv6, neighbor discovery, duplicate address detection, SLAAC,
  stateless DHCPv6 and multicast listener discovery through lwIP.
- DHCPv4 configuration/renewal, DNS A/AAAA lookups, lwIP DNS caching.
- TCP connect/send/receive/close, listener/accept, retransmission, flow control,
  ordered delivery and receive backpressure.
- UDP send/receive, datagram boundaries and source address/port reporting.
- HTTP/1.1 GET with Content-Length, chunked decoding, trailers, informational
  responses and connection-close delimiting. Absolute transaction deadline,
  bounded headers/body, malformed framing rejection and binary-safe output.
- HTTPS GET using Mbed TLS 4.3.0 with TLS 1.2/1.3, a bundled CA root store,
  mandatory certificate-chain and hostname validation, and no plaintext
  fallback. Certificate validation uses the UEFI firmware clock; HTTPS fails
  closed if that clock is unavailable or invalid.
- A basic desktop browser with Lexbor 3.0.0 HTML parsing, an editable address bar,
  back/forward/reload, relative HTTP/HTTPS links and scrollable text-only page output.
- Native kernel C API (`include/network.h`) and built-in CPython bindings.

## Python API

Run with `python -c CODE` or a Python file already imported into FAT32.
Functions accept positional arguments; timeout values are milliseconds, 0 to
120000. Timeout raises `TimeoutError`, invalid arguments raise `ValueError`,
other network failures raise `OSError`.

```python
import phobos as net

net.net_wait(10000)
print(net.netinfo())
print(net.resolve("example.com"))
print(net.resolve("example.com", True))  # AAAA
status, body = net.http_get("https://example.com/", 1048576, 15000)
print(status, body.decode("utf-8", errors="replace"))

sock = net.tcp_connect("example.com", 80, 10000)
try:
    request = b"GET / HTTP/1.1\r\nHost: example.com\r\nConnection: close\r\n\r\n"
    offset = 0
    while offset < len(request):
        offset += net.tcp_send(sock, request[offset:])
    while True:
        data = net.tcp_recv(sock, 4096)
        if not data:  # peer sent FIN
            break
        print(data)
finally:
    net.socket_close(sock)
```

Additional positional calls (replace the variable names with your values):

| Call | Behavior |
| --- | --- |
| `net.tcp_connect(host, port, 10000, True)` | Resolve/connect using IPv6 |
| `net.tcp_listen(port, False)` | IPv4 listener |
| `net.tcp_accept(listener, 10000)` | Wait for an incoming connection |
| `net.tcp_send(sock, data, 10000)` | Queue bytes, possibly partially |
| `net.tcp_recv(sock, 4096, 10000)` | Read available stream bytes |
| `net.udp_open(0, False)` | IPv4 UDP socket with ephemeral port |
| `net.udp_sendto(sock, host, port, data, 10000)` | Send a datagram |
| `net.udp_recvfrom(sock, 65535, 10000)` | Return `(bytes, (address, port))` |
| `net.socket_close(sock)` | Close, idempotently |
| `net.net_poll()` | Service networking in CPU-bound loops |

Socket
objects own their native handles and close on garbage collection; explicitly
close them when done. A receive buffer too small for a UDP datagram raises an
error and discards that datagram. UDP queues hold eight datagrams per socket.
The kernel has sixteen socket handles; each TCP connection has a 32 KiB receive
buffer. TCP receive returns available bytes and does not promise to fill the
requested size. Send reports bytes queued, not remote application receipt.

For connections from the host into a guest TCP listener, add e.g.
`hostfwd=tcp:127.0.0.1:8080-:8080` to `-netdev user,id=net0`. The guest can listen
on port 8080 with `tcp_listen(8080)`.

## Execution model and current limits

lwIP runs with `NO_SYS=1`: the shell, desktop loop, timed waits and blocking
network operations pump packets and lwIP timers. It is never invoked by an ISR.
Long CPU-bound Python/native work must periodically call `net_poll`/`ph_net_poll`;
there is no independent network thread or preemptive process scheduler yet.

Only RTL8139 is supported by this driver. E1000, virtio-net, Wi-Fi and physical
hardware variants have not been ported/tested. DMA assumes PhobOS's existing
identity-mapped kernel BSS below 4 GiB. RDRAND is required for DNS transaction
IDs and TCP sequence randomization; without it networking is disabled rather
than using deterministic pseudo-entropy.

QEMU's libslirp backend drops IPv6 fragment extension headers in its
[IPv6 input dispatcher](https://qemu.googlesource.com/libslirp/+/refs/heads/master/src/ip6_input.c).
The guest's captured fragmented IPv6 UDP packets had valid reassembled checksums,
but the host received no reply in the integration test. Keep IPv6 UDP datagrams
below the path MTU (at most 1452 payload bytes on a 1500-byte link; 1232 is suitable
for the IPv6 minimum MTU). IPv6 TCP and unfragmented UDP are tested end to end;
IPv6 fragment reassembly remains unverified with this backend. IPv4 UDP
fragmentation/reassembly is tested with 8192-byte datagrams.

These are kernel/Python-specific APIs, not a POSIX socket ABI or a Ring 3 syscall
interface. Python's standard `socket`, `ssl`, `requests` and `urllib` are not
made operational by these bindings. The browser remains text-only: CSS layout,
images, JavaScript, cookies, HTTP/2 and HTTP/3/QUIC are **not implemented**.
The HTTP helper returns redirects as their original status/body, does not follow
them, requests uncompressed content and rejects unsupported content encodings.
HTTPS relies on a correct UEFI clock and the bundled root store; there is no
certificate bypass or HTTP downgrade.

## Verification

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/build.ps1 -CompileOnly
py tools/test_network.py
py tools/test_network.py --internet
py tools/test_network.py --no-nic
```

Tests boot the actual EFI/kernel and execute the built-in Python bindings. They
copy the disk to `build/network-test` (or `build/network-no-nic-test`) and replace
`HELLO.PY` **only in that copy**. This also works when the FAT32 root directory
has no spare entries. Local loopback fixtures exercise DHCP, link down/up,
TCP streaming, incoming connections, IPv4 UDP fragmentation, IPv6 TCP/UDP,
socket lifetime, HTTP framing, half-megabyte binary responses, timeouts,
malformed input and rejection of a self-signed TLS certificate.
`--internet` additionally requires working host internet/DNS and checks public
A/AAAA resolution, HTTP and HTTPS from `example.com`, and rejection of the
wrong-host certificate at `wrong.host.badssl.com`. OpenSSL is required to
generate the local untrusted-certificate fixture. `--no-nic` verifies graceful
boot without an adapter. Tests do not silently skip failed network checks.

Each successful run writes `result.json` with the EFI hash, actual guest PASS
markers, serial log path and packet capture path. A new run removes the old
success result first. Wire traffic is saved as `network.pcap` for inspection.
