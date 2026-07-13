#include "data/circular_buffer.h"


void circ_buffer_init(CircBuffer *buffer, const uint8_t *backing_buffer, const uint16_t capacity) {
    if(buffer == NULL) return;

    memset(buffer, 0, capacity);

    buffer->backing_buffer = backing_buffer;
    buffer->capacity = capacity;
    buffer->read_idx = 0;
    buffer->write_idx = 0;
}

bool cric_buffer_can_read(const CircBuffer *buffer) {
    return buffer->write_idx == buffer->read_idx;
}
bool cric_buffer_can_write(const CircBuffer *buffer) {
    return (buffer->write_idx + 1) % buffer->capacity == buffer->read_idx;
}

bool circ_buffer_write(CircBuffer *buffer, const uint8_t value) {
    if(!circ_buffer_can_write(buffer)) {
        return false;
    }

    buffer->backing_buffer[buffer->write_idx] = value;
    buffer->write_idx = (buffer->write_idx + 1) % buffer->capacity;
    return true;
}

bool circ_buffer_read(CircBuffer *buffer, uint8_t *value) {
    if(!circ_buffer_can_read(buffer)) {
        return false;
    }

    *value = buffer->backing_buffer[buffer->read_idx];
    buffer->read_idx = (buffer->read_idx + 1) % buffer->capacity;
    return true;
}
