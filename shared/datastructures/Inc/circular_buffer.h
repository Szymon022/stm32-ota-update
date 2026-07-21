#ifndef CIRCULAR_BUFFER_H
#define CIRCULAR_BUFFER_H

#include <stdint.h>
#include <string.h>
#include <stdbool.h>

typedef struct {
    uint8_t *backing_buffer;
    uint16_t capacity;
    uint16_t read_idx;
    uint16_t write_idx;
} CircBuffer;

bool circ_buffer_init(CircBuffer *buffer, uint8_t *backing_buffer, const uint16_t capacity);
bool circ_buffer_write(CircBuffer *buffer, const uint8_t value);
bool circ_buffer_read(CircBuffer *buffer, uint8_t *value);
bool circ_buffer_can_read(const CircBuffer *buffer);
bool circ_buffer_can_write(const CircBuffer *buffer);
void circ_buffer_flush(CircBuffer *buffer);

#endif //CIRCULAR_BUFFER_H
