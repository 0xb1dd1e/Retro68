struct Plain { ~Plain (); };
struct Virtual { virtual ~Virtual (); };

/* Avoid the option's existing incomplete mangling of the test wrappers.  */
extern "C" {
void destroy_plain (Plain *p) { p->~Plain (); }
void delete_plain (Plain *p) { delete p; }
void destroy_virtual (Virtual *p) { p->~Virtual (); }
void delete_virtual (Virtual *p) { delete p; }
void automatic_plain () { Plain object; }
}
