// Tree-sitter 0.25.10 resets the scanner with (NULL, 0). The 0.20.5 C++
// scanner forwards the pointer to memcpy even when the length is zero.
// Supply an address for that one state. Preserve every nonempty byte sequence.
void anatomia_cpp_deserialize(void *payload, const char *data, unsigned length);

void tree_sitter_cpp_external_scanner_deserialize(void *payload, const char *data,
                                                   unsigned length) {
    static const char empty = 0;
    anatomia_cpp_deserialize(payload, !data && length == 0 ? &empty : data, length);
}
