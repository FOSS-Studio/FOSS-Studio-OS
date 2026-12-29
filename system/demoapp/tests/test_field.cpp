// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "../../dds/msg.h"
#include "../../launcher/tests/check.h"
#include "../field.h"

#include <string.h>

int main() {
    Field f{};
    f.focused = true;
    field_type(&f, 'a');
    field_type(&f, 0xE7);
    check("escreve-utf8", strcmp(f.text, "a\xC3\xA7") == 0);
    field_type(&f, kTextBackspace);
    check("apaga-um-caractere-inteiro", strcmp(f.text, "a") == 0);
    field_type(&f, kTextBackspace);
    field_type(&f, kTextBackspace);
    check("apagar-vazio", f.len == 0 && f.text[0] == 0);
    for (int i = 0; i < 300; i++) field_type(&f, 0xE7);
    check("campo-cheio-nao-estoura", f.len < sizeof f.text && f.len % 2 == 0 && f.text[f.len] == 0);
    field_type(&f, kTextEnter);
    check("enter-tira-o-foco", !f.focused);
    check("acerto-do-campo", field_hit(480, 800, 240, 100) && !field_hit(480, 800, 240, 400));
    return done();
}
