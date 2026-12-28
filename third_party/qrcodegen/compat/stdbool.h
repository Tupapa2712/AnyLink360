/* AnyLink 360: el SDK de Xbox 360 no trae <stdbool.h>. Solo para compilar
 * qrcodegen como C++; no forma parte de la biblioteca. */
#ifndef ANYLINK_COMPAT_STDBOOL_H
#define ANYLINK_COMPAT_STDBOOL_H
#ifndef __cplusplus
#error qrcodegen se compila como C++ en Xbox 360
#endif
#define __bool_true_false_are_defined 1
#endif
