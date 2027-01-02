#pragma once

#include "esp_err.h"

#define STORAGE_BASE_PATH "/littlefs"

// Function to initialize the littlefs file system
esp_err_t littlefs_mount(void);

// Function to unmount the littlefs file system
esp_err_t littlefs_unmount(void);