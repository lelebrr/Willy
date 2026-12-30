#ifndef __HELPERS_JS_H__
#define __HELPERS_JS_H__
#if !defined(LITE_VERSION) && !defined(DISABLE_INTERPRETER)
#include "core/willy_serial_cmds.h"
#include <FS.h>

extern "C" {
#include <mquickjs.h>
// JS_IsObject, JS_ToBool, JS_GetTypedArrayBuffer, JS_GetOwnPropertyByIndex and
// JS_NewUint8ArrayCopy are provided by the linked mquickjs (0.0.6); the old
// inline shims here collided with those declarations.
}

#include <globals.h>
#include <string.h>

extern "C" {
void js_fatal_error_handler(JSContext *ctx);
bool JS_IsTypedArray(JSContext *ctx, JSValue val);
}

struct FileParamsJS {
  FS *fs;
  String path;
  bool exist;
  u_int8_t paramOffset;
};
FileParamsJS js_get_path_from_params(JSContext *ctx, JSValue *argv,
                                     bool checkIfexist = true,
                                     bool legacy = false);

JSValue js_value_from_json_variant(JSContext *ctx, JsonVariantConst value);

void internal_print(JSContext *ctx, JSValue *this_val, int argc, JSValue *argv,
                    uint8_t printTft, uint8_t newLine);

#endif
#endif
