# Infieit Common Library

This library contains common utilities and components used across the Infieit project.

## Components

- **app**: Application framework classes
- **basic**: Basic definitions and utilities
- **queue**: Queue implementations
- **thread**: Thread management utilities
- **timer**: Timer implementations

## Usage

To use this library in your project, simply include the required headers:

```cpp
#include "app/InfiApplication.h"
#include "thread/thread_pool.h"
// etc.
```

## Installation

This library is designed to be used with vcpkg:

```
vcpkg install infieit-common
```