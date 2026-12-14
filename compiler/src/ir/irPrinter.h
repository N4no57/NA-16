#ifndef NA_16_IRPRINTER_H
#define NA_16_IRPRINTER_H

#include <error.h>
#include <stdio.h>

#include "ir.h"

Error emit_ir(FILE *output, const IRModule *module);

#endif //NA_16_IRPRINTER_H
