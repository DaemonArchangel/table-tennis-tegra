#!/usr/bin/env python3
"""CPU model of 1x depth stencil extraction; not a GPU validation."""
import random
import unittest


def shader_coords(x, y, src_pitch, dst_pitch, delta):
    tile = ((y // 16) * dst_pitch + x // 80 + delta) & 2047
    return (tile % src_pitch * 80 + x % 80,
            tile // src_pitch * 16 + y % 16)


def physical_word(x, y, pitch, base):
    tile = (base + y // 16 * pitch + x // 80) % 2048
    return tile * 1280 + (y % 16) * 80 + x % 80


def legacy_stencil_passes(values):
    # Original zero-clear plus one masked stencil replacement per bit.
    dest = [0] * len(values)
    for bit in range(8):
        for i, value in enumerate(values):
            if value & (1 << bit):
                dest[i] |= 1 << bit
    return bytes(dest)


def packed_bytes(values):
    return b''.join(sum((values[i + j] & 255) << (8 * j)
                        for j in range(4)).to_bytes(4, 'little')
                    for i in range(0, len(values), 4))


class StencilTransfer(unittest.TestCase):
    def test_physical_address_equivalence(self):
        rng = random.Random(0x545407DF)
        for _ in range(100000):
            src_pitch, dst_pitch = rng.randint(1, 64), rng.randint(1, 64)
            src_base, dst_base = rng.randrange(2048), rng.randrange(2048)
            tile = rng.randrange(2048)
            x = (tile % dst_pitch) * 80 + rng.randrange(80)
            y = (tile // dst_pitch) * 16 + rng.randrange(16)
            sx, sy = shader_coords(x, y, src_pitch, dst_pitch, dst_base - src_base)
            self.assertEqual(physical_word(x, y, dst_pitch, dst_base),
                             physical_word(sx, sy, src_pitch, src_base))

    def test_wrap_and_tile_edges(self):
        for delta in (-2047, -1, 0, 1, 2047):
            for pitch in (1, 16, 32, 64):
                for x in (0, 39, 40, 76, 79, 80, pitch * 80 - 1):
                    if x >= pitch * 80:
                        continue
                    for y in (0, 15, 16, 31):
                        sx, sy = shader_coords(x, y, pitch, pitch, delta)
                        self.assertEqual(physical_word(x, y, pitch, delta),
                                         physical_word(sx, sy, pitch, 0))

    def test_all_stencil_values_and_byte_order(self):
        values = list(range(256))
        self.assertEqual(packed_bytes(values), legacy_stencil_passes(values))
        self.assertEqual(packed_bytes([0x01, 0x80, 0x55, 0xFF]), b'\x01\x80\x55\xff')
        rng = random.Random(23)
        values = [rng.randrange(256) for _ in range(4096)]
        self.assertEqual(packed_bytes(values), legacy_stencil_passes(values))


if __name__ == '__main__':
    unittest.main()
