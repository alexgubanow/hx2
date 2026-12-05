#pragma once
// Serial console (esp_console REPL on the USB console). Each command is posted to the app
// task as an Event::Command; the console task waits for the app's answer and prints it.

#include "esp_err.h"

namespace hx2::console {

esp_err_t start();   // from a task on config::kAppCore

}  // namespace hx2::console
