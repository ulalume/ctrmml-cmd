# Writes INPUT_FILE as a C++ array to OUTPUT_FILE.
file(READ "${INPUT_FILE}" TEMPLATE_HEX HEX)
string(REGEX REPLACE "(..)" "0x\\1," TEMPLATE_ARRAY "${TEMPLATE_HEX}")
file(WRITE "${OUTPUT_FILE}"
"#include \"export/template_rom_data.h\"

namespace ctrmml_embedded
{
const uint8_t kTemplateRomData[] = {${TEMPLATE_ARRAY}};
const size_t kTemplateRomSize = sizeof(kTemplateRomData);
}
")
