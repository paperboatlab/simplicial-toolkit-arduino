# LicenseRef-Paperboat-Simplicial-Toolkit-for-Arduino
"""What tools/try-tables.sh does with the examples' flows and their runs. It needs Python's standard library alone.

tables.py run-for IN.psf OUT.psf SECONDS             the flow as it is, as a run that ends
tables.py on-station IN.psf OUT.psf NAME PATH        the flow as it is, on another station
tables.py free-port                                  a port of this computer that nothing is on
tables.py emulated FLOW.psf PORT                     the flow run on an emulated Uno by the station on PORT: a run has
                                                     no command for that, so the station is told as its page tells it.
                                                     It prints the run's messages, as a run's log has them
tables.py blink RUN.log                              Blink's run: the light as fast as the slider says
tables.py motor RUN.log ROW [STATION]                Motor speed's run: its speed at the end and the time to settle

RUN.log is what `simplicial open FLOW.psf --run` prints. STATION is given where a station takes the small motor's place.
"""

import base64
import json
import os
import socket
import struct
import sys
import time

# Motor speed's knob asks for this, in every way the flow runs, and settles within this long (2 % of the speed)
ASKED, SETTLED_WITHIN = 10.0, 0.6


def flow(source, target, change):
    with open(source, encoding="utf-8") as file:
        saved = json.load(file)
    change(saved)
    with open(target, "w", encoding="utf-8") as file:
        json.dump(saved, file, indent=2)
        file.write("\n")


def messages(path):
    """The run's messages: each line has the station's name in front."""
    with open(path, encoding="utf-8") as file:
        for line in file:
            at = line.find("{")
            if at < 0:
                continue
            try:
                yield json.loads(line[at:])
            except ValueError:
                continue


def read(path):
    """Each signal's samples as (time, value), the run's status and what it warned."""
    signals, status, warned = {}, None, []
    for message in messages(path):
        kind = message.get("type")
        for sample in message.get("list", []) if kind == "signals" else [message] if kind == "signal" else []:
            signals.setdefault((sample["node"], sample.get("port")), []).append((sample["t"], sample["v"]))
        if kind == "run.finished":
            status = message["status"]
        if kind == "log" and message["level"] != "info":
            warned.append(message["text"])
    return signals, status, warned


def fail(why):
    print(f"FAIL: {why}")
    sys.exit(1)


def free_port():
    with socket.socket() as one:
        one.bind(("127.0.0.1", 0))
        print(one.getsockname()[1])


def connect(port):
    """A WebSocket to the station, which may still be starting."""
    until = time.monotonic() + 120
    while True:
        try:
            line = socket.create_connection(("127.0.0.1", port), timeout=120)
            break
        except OSError:
            if time.monotonic() > until:
                fail(f"no station on port {port}")
            time.sleep(0.2)
    line.sendall((f"GET / HTTP/1.1\r\nHost: 127.0.0.1:{port}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                  f"Sec-WebSocket-Key: {base64.b64encode(os.urandom(16)).decode()}\r\n"
                  "Sec-WebSocket-Version: 13\r\n\r\n").encode())
    got = line.makefile("rb")
    if b" 101 " not in got.readline():
        fail("the station took no WebSocket")
    while got.readline() not in (b"\r\n", b""):
        pass
    return line, got


def send(line, message):
    data, mask = json.dumps(message).encode(), os.urandom(4)
    size = len(data)  # in as few bytes as hold it, as the protocol asks
    if size < 126:
        head = struct.pack(">BB", 0x81, 0x80 | size)
    elif size < 65536:
        head = struct.pack(">BBH", 0x81, 0x80 | 126, size)
    else:
        head = struct.pack(">BBQ", 0x81, 0x80 | 127, size)
    line.sendall(head + mask + bytes(byte ^ mask[i % 4] for i, byte in enumerate(data)))


def received(got):
    """The station's messages, until it closes."""
    text = b""
    while len(head := got.read(2)) == 2:
        size = head[1] & 0x7F
        if size == 126:
            size = struct.unpack(">H", got.read(2))[0]
        elif size == 127:
            size = struct.unpack(">Q", got.read(8))[0]
        data = got.read(size)
        if head[0] & 0x0F > 2:  # a ping, a pong or the end
            continue
        text += data
        if head[0] & 0x80:
            yield json.loads(text)
            text = b""


def emulated(path, port):
    with open(path, encoding="utf-8") as file:
        saved = json.load(file)
    line, got = connect(int(port))
    send(line, {"type": "target.run", "flow_file": os.path.abspath(path), "graph": saved["flow"],
                "settings": {**saved["run"], "on": "arduino/uno-r3", "emulated": True}})
    for message in received(got):
        if message.get("type") in ("signal", "signals", "log", "run.started", "run.finished", "target.state"):
            print("[station]", json.dumps(message))
        if message.get("type") == "target.state" and "refused" in message:
            fail(f"the run is refused: {message['refused']['text']}")
        if message.get("type") == "run.finished":
            return
    fail("the station closed before the run ended")


def blink(path):
    signals, status, warned = read(path)
    if status != "done":
        fail(f"the run ended {status}: {warned}")
    light = next((samples for (node, _), samples in signals.items() if node == "light"), None)
    if not light:
        fail("the run has no signal of the light")
    on = [t for (_, before), (t, now) in zip(light, light[1:]) if not before and now]
    periods = [b - a for a, b in zip(on, on[1:])]
    # the slider starts at 1 Hz
    if len(periods) < 3 or any(abs(p - 1.0) > 0.05 for p in periods):
        fail(f"the light goes on at {on}: not once a second")
    print(f"Blink: the light goes on once a second ({len(on)} times)")


def motor(path, row, station=None):
    signals, status, warned = read(path)
    if status != "done":
        fail(f"the run ended {status}: {warned}")
    asked, speed = signals.get(("plot", "a")), signals.get(("plot", "b"))
    if not asked or not speed:
        fail("the run has no speed to read")
    taken = "D2 comes from the station, not from shaft's input"
    if station and taken not in warned:
        fail(f"the small motor wasn't replaced by {station}'s: {warned}")
    target = asked[-1][1]
    if abs(target - ASKED) > 0.01:
        fail(f"the knob asks for {target} rad/s, not {ASKED}")
    outside = [t for t, v in speed if abs(v - target) > 0.02 * target]
    settled = next((t for t, _ in speed if not outside or t > outside[-1]), None)
    last = [v for t, v in speed if t > speed[-1][0] - 0.5]
    end = sum(last) / len(last)
    print(f"{row}: {end:.2f} rad/s at the end (asked {target:.2f}), at most {max(v for _, v in speed):.2f}, "
          f"settled within 2 % after {'never' if settled is None else f'{settled:.2f} s'}")
    if abs(end - target) > 0.2 or settled is None or settled > SETTLED_WITHIN:
        fail(f"{row} doesn't hold {target} rad/s within {SETTLED_WITHIN} s")


def main(argv):
    what, rest = argv[0], argv[1:]
    if what == "run-for":
        source, target, seconds = rest
        # without the saved "on": the run is on this computer, whatever board the flow was left on
        flow(source, target, lambda f: f.update(run={"duration": float(seconds), "dt": f["run"]["dt"]}))
    elif what == "on-station":
        source, target, name, path = rest
        flow(source, target, lambda f: f.update(station={"name": name, "path": path}))
    elif what == "free-port":
        free_port()
    elif what == "emulated":
        emulated(*rest)
    elif what == "blink":
        blink(*rest)
    elif what == "motor":
        motor(*rest)
    else:
        fail(f"no such thing: {what}")


if __name__ == "__main__":
    main(sys.argv[1:])
