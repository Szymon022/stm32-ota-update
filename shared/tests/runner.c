#include "unity.h"

extern void run_circular_buffer_test();

void (*suite_setUp)(void) = NULL;
void (*suite_tearDown)(void) = NULL;

void setUp() {
    if(suite_setUp != NULL) {
        suite_setUp();
    }
}

void tearDown() {
    if(suite_tearDown != NULL) {
        suite_tearDown();
    }
}

int main() {
    UNITY_BEGIN();

    run_circular_buffer_test();

    return UNITY_END();
}
