file(READ "${HTML}" html_str)
file(READ "${CSS}" css_str)
file(READ "${JS}" js_str)
string(REPLACE "/*__XFER_CSS__*/" "${css_str}" bundled "${html_str}")
string(REPLACE "/*__XFER_JS__*/" "${js_str}" bundled "${bundled}")
set(tmp_bin "${OUT}.bundle.tmp")
file(WRITE "${tmp_bin}" "${bundled}")
file(READ "${tmp_bin}" hex_data HEX)
file(SIZE "${tmp_bin}" byte_len)
file(REMOVE "${tmp_bin}")
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," c_bytes "${hex_data}")
file(WRITE "${OUT}"
  "#ifndef XFER_GUI_ASSETS_H\n"
  "#define XFER_GUI_ASSETS_H\n"
  "#include <stddef.h>\n"
  "static const unsigned char g_xfer_gui_html_bytes[] = {${c_bytes}0x00};\n"
  "static const size_t g_xfer_gui_html_len = ${byte_len}u;\n"
  "#endif\n"
)
