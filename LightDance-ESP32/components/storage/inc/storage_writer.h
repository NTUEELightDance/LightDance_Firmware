#pragma once

#include "esp_err.h"
#include <stdio.h>

// Function to open the storage file
esp_err_t storage_open(const char* file_path);

// Function to write the data to the storage file
esp_err_t storage_write(const void* data, size_t len);

// Function to close the storage file after writing
esp_err_t storage_close(void);