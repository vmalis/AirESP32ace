#!/usr/bin/env python3
# AirESP32ace
# Created by VM, November 2026
"""Decode city glyphs from the actual shared LVGL renderer. No board or network."""
import argparse
import ctypes as C
import json
from pathlib import Path
import time

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("library", type=Path)
    args = parser.parse_args()
    lib = C.CDLL(str(args.library.resolve()))
    ptr, uint = C.c_void_p, C.c_uint32
    lib.airspace_renderer_initialize.argtypes = [C.c_char_p]
    lib.airspace_renderer_initialize.restype = C.c_bool
    assert lib.airspace_renderer_initialize(bytes(ROOT / "assets"))
    lib.lv_font_get_glyph_dsc.argtypes = [ptr, ptr, uint, uint]
    lib.lv_font_get_glyph_dsc.restype = C.c_bool
    lib.lv_draw_buf_create.argtypes = [uint, uint, C.c_int, uint]
    lib.lv_draw_buf_create.restype = ptr
    lib.lv_draw_buf_goto_xy.argtypes = [ptr, uint, uint]
    lib.lv_draw_buf_goto_xy.restype = ptr
    lib.lv_draw_buf_destroy.argtypes = [ptr]
    lib.lv_font_get_glyph_bitmap.argtypes = [ptr, ptr]
    lib.lv_font_get_glyph_bitmap.restype = ptr
    lib.lv_font_glyph_release_draw_data.argtypes = [ptr]

    # lv_font_glyph_dsc_t prefix plus aligned spare storage for LVGL's private fields.
    class Glyph(C.Structure):
        _fields_ = [("resolved", ptr), ("advance", C.c_uint16), ("width", C.c_uint16),
                    ("height", C.c_uint16), ("rest", C.c_uint64 * 16)]

    def raster(font, character):
        g = Glyph()
        assert lib.lv_font_get_glyph_dsc(font, C.byref(g), ord(character), 0), character
        if character == " ":
            return b""
        assert g.width and g.height and g.resolved, character
        buf = lib.lv_draw_buf_create(g.width, g.height, 0x0e, 0)  # LV_COLOR_FORMAT_A8
        try:
            assert buf and lib.lv_font_get_glyph_bitmap(C.byref(g), buf)
            pixels = b"".join(C.string_at(lib.lv_draw_buf_goto_xy(buf, 0, row), g.width)
                              for row in range(g.height))
            assert any(pixels), character
            return pixels
        finally:
            lib.lv_font_glyph_release_draw_data(C.byref(g))
            lib.lv_draw_buf_destroy(buf)

    catalog = json.loads((ROOT / "companion/AirspaceCompanion/Sources/AirspaceCompanion/Resources/AirportCities.json").read_text())
    cities = catalog["airports"].values()
    chars = {c for row in cities for c in (row["city"] + row["city"].upper())}
    for size in (12, 14):
        font = C.addressof(C.c_byte.in_dll(lib, f"airspace_city_{size}"))
        stock = C.addressof(C.c_byte.in_dll(lib, f"lv_font_montserrat_{size}"))
        for c in sorted(chars):
            pixels = raster(font, c)
            if ord(c) < 127:
                assert pixels == raster(stock, c), (size, c)
        for plain, accent in [("u", "ü"), ("U", "Ü"), ("a", "ã"), ("e", "ȩ"), ("e", "ế")]:
            assert raster(font, accent) != raster(font, plain), (size, accent)
    print(f"PASS: decoded {len(chars)} distinct city glyphs at 12 and 14 px "
          f"for {len(cities):,} airports; ASCII unchanged, accent pixels present.")

    # Render the instrument, not a system text view. Compare pixels only in
    # the origin city label, so clock and route animations cannot satisfy it.
    lib.airspace_renderer_set_flight.argtypes = [C.c_char_p]*13 + [C.c_float] + [C.c_int]*3
    lib.airspace_renderer_set_flight_timing.argtypes = (
        [C.c_char_p]*8 + [C.c_bool] + [C.c_int]*5 + [C.c_int64]*4)
    lib.airspace_renderer_pixels.restype = ptr
    now = int(time.time())
    for page, airborne, (x, y, width, height) in [
        (6, False, (87, 135, 132, 19)), (8, True, (0, 257, 116, 16))
    ]:
        def city_panel(name):
            lib.airspace_renderer_set_flight(
                b"TEST1", b"TST1", b"XX", b"Test", b"A320",
                b"DUS", name.encode(), b"MUC", b"Munich", b"", b"", b"", b"",
                0.5 if airborne else 0.0, 9000 if airborne else 0, 0, 0)
            lib.airspace_renderer_set_flight_timing(
                b"En route" if airborne else b"Scheduled", b"cruising" if airborne else b"",
                b"enroute" if airborne else b"preflight", b"", b"", b"", b"DE", b"DE",
                False, 500, 3600, 3600, 3600, 3600, now-600 if airborne else now+7200,
                now-600 if airborne else 0, now+14400, 0)
            lib.airspace_renderer_set_page(page)
            lib.airspace_renderer_render()
            frame = lib.airspace_renderer_pixels()
            stride = lib.airspace_renderer_stride_bytes()
            return b"".join(C.string_at(frame + (y+row)*stride + x*2, width*2)
                            for row in range(height))
        plain = city_panel("Dusseldorf")
        accented = city_panel("Düsseldorf")
        assert accented != plain and city_panel("Dusseldorf") == plain, page
    print("PASS: changing only the accent changes the actual countdown and Details city pixels.")


if __name__ == "__main__":
    main()
