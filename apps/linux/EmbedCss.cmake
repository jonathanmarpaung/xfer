file(READ "${IN_CSS}" RAW_HEX HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," BYTES "${RAW_HEX}")
file(WRITE "${OUT_H}"
"#ifndef XFER_LINUX_CSS_H\n"
"#define XFER_LINUX_CSS_H\n"
"static const char k_xfer_linux_css[] = { ${BYTES} 0x00 };\n"
"#endif\n"
)
