#include "AutoCompleteTextViewCAPI.hpp"
#include "AutoCompleteTextView.hpp"
using rootos::AutoCompleteTextView;
namespace { inline AutoCompleteTextView* c(uint64_t h){return reinterpret_cast<AutoCompleteTextView*>(h);} }
extern "C" {
uint64_t autocompletetextview_create() { return reinterpret_cast<uint64_t>(new AutoCompleteTextView()); }
void autocompletetextview_set_text(uint64_t h, const char* t) { if(auto* p=c(h)) p->setText(t?t:""); }
const char* autocompletetextview_get_text(uint64_t h) { auto* p=c(h); return p?p->getText().c_str():""; }
void autocompletetextview_set_hint(uint64_t h, const char* t) { if(auto* p=c(h)) p->setHint(t?t:""); }
}
