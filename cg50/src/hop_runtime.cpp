// What full hop (PHYSICS=hop) needs of libstdc++'s compiled part, and nothing more: the heap behind
// new and delete, and the few calls its containers and shared pointers make. Linking libstdc++
// itself brings its exception machinery and getenv, which gint doesn't have. Nothing here throws:
// what would is a bug, and stops the add-in.
#include <stdlib.h>

#include <memory>
#include <new>

void * operator new(size_t n) {
	if (void * p = malloc(n ? n : 1))
		return p;
	abort();
}
void operator delete(void * p) noexcept { free(p); }
void operator delete(void * p, size_t) noexcept { free(p); }

namespace std {
void __throw_length_error(const char *) { abort(); }
void __throw_bad_array_new_length() { abort(); }
// make_shared's deleter lookup, without RTTI: the tag's own identity.
bool _Sp_make_shared_tag::_S_eq(const type_info & ti) noexcept { return &ti == &_S_ti(); }
} // namespace std
