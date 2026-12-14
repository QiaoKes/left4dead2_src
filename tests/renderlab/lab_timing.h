#pragma once

#include <d3d11.h>
#include <functional>
#include <string>

// Only wrap idempotent Draw/Dispatch calls. Input updates, shader creation,
// target clears, history swaps and staging copies must stay outside this scope.
void LabDraw(const std::string& name, ID3D11DeviceContext* context, const std::function<void()>& submit);
