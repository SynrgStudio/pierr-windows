#pragma once

#include <QList>

#include <functional>

/** Registers the gadgets whose lists and maps go through JSON (core/Json.h). */
namespace Registry {
void registerTypes();
/** Modules add their own with `PIERR_REGISTER(registerGadget<T>())` at file scope. */
QList<std::function<void()>> &extras();
}

#define PIERR_REGISTER_CONCAT2(a, b) a##b
#define PIERR_REGISTER_CONCAT(a, b) PIERR_REGISTER_CONCAT2(a, b)
#define PIERR_REGISTER(...) \
    static const bool PIERR_REGISTER_CONCAT(pierrRegistered, __LINE__) = [] { Registry::extras().append([] { __VA_ARGS__; }); return true; }()
