"""Bit-error-rate test: Pi sends known patterns, the STM32 echoes them back."""
import random

from hil import frame


def make_patterns(seed: int, count: int, size: int) -> list:
    if not 1 <= size <= frame.MAX_PAYLOAD:
        raise ValueError("size must be 1..32")
    rng = random.Random(seed)
    pats = [bytes(rng.randrange(256) for _ in range(size)) for _ in range(count)]
    if pats:
        pats[0] = bytes([frame.SYNC]) + pats[0][1:]   # always exercise the sync byte in payload
    return pats


def bit_error_stats(sent: list, received: list) -> dict:
    lost = errors = bits = 0
    for s, r in zip(sent, received):
        if r is None:
            lost += 1
            continue
        n = min(len(s), len(r))
        bits += 8 * len(s)
        errors += sum(bin(a ^ b).count("1") for a, b in zip(s[:n], r[:n]))
        errors += 8 * (len(s) - n)          # missing bytes in a short reply are errors
    return {
        "frames_sent": len(sent),
        "frames_lost": lost,
        "bits_compared": bits,
        "bit_errors": errors,
        "ber": errors / bits if bits else 0.0,
    }


def run_bert(link, count: int, size: int, seed: int, timeout_s: float = 1.0):
    sent = make_patterns(seed, count, size)
    received = []
    for p in sent:
        link.send(frame.CMD_ECHO, p)
        received.append(link.wait_echo(timeout_s))
    return sent, received
