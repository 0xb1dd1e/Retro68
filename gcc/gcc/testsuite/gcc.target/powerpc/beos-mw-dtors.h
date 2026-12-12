struct Plain { ~Plain (); };
struct Virtual { virtual ~Virtual (); };

/* Keep the call tests independent of symbol mangling.  */
extern "C" {
void destroy_plain (Plain *p) { p->~Plain (); }
void delete_plain (Plain *p) { delete p; }
void destroy_virtual (Virtual *p) { p->~Virtual (); }
void delete_virtual (Virtual *p) { delete p; }
void automatic_plain () { Plain object; }
}
