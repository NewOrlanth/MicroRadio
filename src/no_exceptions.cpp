// L'appli est compilee sans exceptions. Sans ce fichier, std::string et std::vector
// tirent de libstdc++ toute la machinerie des exceptions (~170 Ko). Ces fonctions ne
// servent qu'en cas d'erreur fatale (memoire epuisee) : on arrete simplement le programme.
#include <stdlib.h>
#include <new>
#include <string>
#include <bits/functexcept.h>

// Instanciees ici (sans exceptions) pour ne pas tirer string-inst.o de libstdc++.
template class std::basic_string<char>;
template class std::basic_string<wchar_t>;

void* operator new(size_t n)
{
    void* p = malloc(n ? n : 1);
    if (!p) abort();
    return p;
}
void* operator new[](size_t n) { return operator new(n); }
void operator delete(void* p) noexcept { free(p); }
void operator delete[](void* p) noexcept { free(p); }
void operator delete(void* p, size_t) noexcept { free(p); }
void operator delete[](void* p, size_t) noexcept { free(p); }

namespace std {
void __throw_bad_alloc() { abort(); }
void __throw_bad_array_new_length() { abort(); }
void __throw_length_error(const char*) { abort(); }
void __throw_logic_error(const char*) { abort(); }
void __throw_out_of_range(const char*) { abort(); }
void __throw_out_of_range_fmt(const char*, ...) { abort(); }
void __throw_invalid_argument(const char*) { abort(); }
}  // namespace std
