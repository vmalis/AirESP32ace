#!/usr/bin/env python3
# AirESP32ace
# Created by VM, November 2026
"""Verify the Radar background against supplied RGB565 pixels in the actual native renderer."""
import argparse
from array import array
import ctypes
from pathlib import Path
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("library", type=Path, help="built libAirspaceRenderer")
    args = parser.parse_args()
    lib = ctypes.CDLL(str(args.library.resolve()))
    lib.airspace_renderer_initialize.argtypes = [ctypes.c_char_p]
    lib.airspace_renderer_initialize.restype = ctypes.c_bool
    lib.airspace_renderer_pixels.restype = ctypes.c_void_p
    lib.airspace_renderer_set_page.argtypes = [ctypes.c_int]
    lib.airspace_renderer_set_map.argtypes = [ctypes.c_int, ctypes.c_void_p, ctypes.c_size_t]
    lib.app_display_radar_background.restype = ctypes.c_uint32
    with tempfile.TemporaryDirectory() as asset_dir:
        if not lib.airspace_renderer_initialize(bytes(Path(asset_dir))):
            raise RuntimeError("could not initialize renderer")
        width, height = lib.airspace_renderer_width(), lib.airspace_renderer_height()
        byte_stride = lib.airspace_renderer_stride_bytes()
        if (width, height) != (466, 466) or byte_stride < 2 * width or byte_stride % 2:
            raise AssertionError("unexpected RGB565 framebuffer dimensions")

        def draw(expected):
            lib.airspace_renderer_set_page(0)  # AIRSPACE_PREVIEW_RADAR_MAIN
            lib.airspace_renderer_render()
            actual = lib.app_display_radar_background()
            if actual != expected:
                raise AssertionError(f"Radar background {actual}, expected {expected}")

        def check_pixels(source):
            ptr = lib.airspace_renderer_pixels()
            if not ptr:
                raise AssertionError("no framebuffer")
            frame = memoryview(ctypes.string_at(ptr, height * byte_stride)).cast('H')
            # Rings, targets, labels and the rotating sweep can cover pixels.
            # Require a substantial area of each row to match exactly; a blank
            # map, wrong stride, wrong tile order or stale revision cannot pass.
            for y in range(height):
                a = y * width
                b = y * (byte_stride // 2)
                matches = sum(source[a + x] == frame[b + x] for x in range(width))
                if matches < width // 4:
                    raise AssertionError(f"Radar row {y}: only {matches} source pixels match")

        # Missing and truncated sources should not be reported as drawn.
        draw(1)
        incomplete = ctypes.create_string_buffer(4)
        lib.airspace_renderer_set_map(0, incomplete, len(incomplete))
        draw(1)
        for rev in (0, 1):
            source = array('H', ((x * 31 + y * 17 + rev * 0x431D + 0x321) & 0xffff
                                  for y in range(height) for x in range(width)))
            lib.airspace_renderer_set_map(0, source.buffer_info()[0], len(source) * 2)
            draw(3)
            check_pixels(source)
            lib.airspace_renderer_set_page(9)  # AIRSPACE_PREVIEW_WEATHER_CURRENT
            lib.airspace_renderer_render()
            draw(3)
            check_pixels(source)
        # The desktop fixture supplies deterministic rain on Weather Radar
        # frame zero. This interior patch contains rain but no labels or UI.
        # It spans the y=127/128 seam between two independently held tiles.
        base = 0x18E3
        flat = array('H', [base]) * (height * width)
        lib.airspace_renderer_set_map(0, flat.buffer_info()[0], len(flat) * 2)

        def rain_patch():
            ptr = lib.airspace_renderer_pixels()
            if not ptr:
                raise AssertionError("no framebuffer for rain overlay")
            frame = memoryview(ctypes.string_at(ptr, height * byte_stride)).cast('H')
            return tuple(frame[y * (byte_stride // 2) + x]
                         for y in range(102, 131) for x in range(120, 143))

        lib.airspace_renderer_set_page(11)  # AIRSPACE_PREVIEW_WEATHER_RADAR
        lib.airspace_renderer_render()
        rain = rain_patch()
        if sum(p != base for p in rain) < len(rain) * 9 // 10:
            raise AssertionError("initial Weather Radar frame did not draw the rain fixture")
        for _ in range(2):
            draw(3)
            # Radar must show the *plain* map, not the previous Weather overlay.
            plain = rain_patch()
            if sum(p == base for p in plain) < len(plain) // 2:
                raise AssertionError("Weather overlay leaked onto the Radar map")
            lib.airspace_renderer_set_page(11)
            lib.airspace_renderer_render()
            if rain_patch() != rain:
                raise AssertionError("same Weather Radar frame lost or double-blended rain on re-entry")
        lib.airspace_renderer_set_map(0, None, 0)
        draw(1)
    print("PASS: Radar draws every RGB565 row across 8 tiles and map revisions; absent/truncated maps rejected; Weather rain survives same-frame re-entry and stays off plain Radar")


if __name__ == "__main__":
    main()
