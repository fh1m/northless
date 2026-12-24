![Northless: a map with a walked path that stops where the satellites were lost](docs/img/banner.png)

# Northless

Your phone knows where you are because satellites tell it. Walk into a building and they stop. Put a robot underwater and they never start.

I wanted to know how long you can go on knowing where you are after the last satellite's gone. To find out, you first need something to carry about, and somewhere to watch it. That's this.

![The station: a camera view, a compass, a map and two graphs, on one screen](docs/img/station.jpg)

*Nine seconds since it was sure. The arrow fades and stays put, and only the compass keeps turning. It would rather say "I don't know" than guess.*

## Two halves

**The pod** is a thumbnail-sized computer (a XIAO ESP32-S3) with three senses:

| Sense | Part | Tells you |
|---|---|---|
| Which way am I facing? | BNO055 | roll, pitch, heading |
| How high am I? | BME280 or BMP280 | air pressure, which drops as you climb |
| Where am I? | a GPS module | a position, when it's in the mood |

Ten times a second it sends one line of thirteen numbers down a USB cable.

**The station** draws that line in a browser: a map, a compass, and the last 45 seconds.

## Try it without a pod

```bash
pip install -e station
python3 pretend_pod.py                                                     # goes for a walk round Parliament
cd station && python3 -m northless_station.app --serial /tmp/northless-pod   # in another terminal
```

Open <http://localhost:8765>. Every minute your walker goes indoors for eighteen seconds.

## The rule I'd keep

**The newest reading wins, and the old one goes in the bin.**

It's tempting to queue readings up so none get lost. Then the screen falls a bit behind, and a bit more, and soon you're steering by where you were ten seconds ago. So there's one slot. A new reading overwrites the last, and nobody waits for anybody. ([`mailbox.py`](station/northless_station/mailbox.py))

## The bug that proves you need a pretend one

If the compass chip comes loose, the pod reports its heading as `nan`: *not a number*. Fair enough.

But web pages can't read `nan`. The browser threw away the whole message, position and all, and the map froze. **One loose wire on the compass, and you lose the map.** The map had done nothing wrong.

It turned up because of a pretend pod whose compass falls off on request:

```bash
python3 pretend_pod.py --broken-compass
```

Now a missing sense arrives as "nothing here", and the rest carry on. There's a test for it.

## How far I got

- **Who did what.** The pod and the station are mine. `pretend_pod.py`, that bug, and the repairs to the page were a coding agent (Claude), in December 2026.
- **Working:** the first pod (`firmware/sensor_pod_v1`), with a real satellite fix, and the station.
- **Written, not proven:** `firmware/northless_pod`, which sends a camera down the same cable.
- **Not started:** the clever part. The four boxes along the bottom say *not wired*, and they aren't. Finding your way by camera and by counting steps is the whole point, and I haven't got there yet.

So for now it knows precisely when it's lost. That's more than most people manage.

## Licence

[MIT](LICENSE). By [Fahim Faisal](https://fh1m.me), Dhaka. The map is from OpenStreetMap's contributors.
