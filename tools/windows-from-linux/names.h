// A few names JUCE 9 needs that the free Windows headers do not have yet. Values from Microsoft's public documentation.
#pragma once
#ifdef __cplusplus
#include <cstring>
#include <intrin.h>
#ifndef __callback
 #define __callback
#endif
#define D2D1_SATURATION_PROP_SATURATION 0
#define UIA_IsReadOnlyAttributeId 40015
#define UIA_CaretPositionAttributeId 40038
#define CaretPosition_Unknown 0
#define CaretPosition_EndOfLine 1
#define CaretPosition_BeginningOfLine 2
#endif
