#pragma once
// ---- Arduino String (semantics of arduino-esp32 WString) ----
class String {
 public:
  std::string s;
  String() {}
  String(const char* c) : s(c ? c : "") {}
  String(const std::string& x) : s(x) {}
  String(char c) : s(1, c) {}
  String(unsigned char v) : s(std::to_string((unsigned)v)) {}
  String(int v) : s(std::to_string(v)) {}
  String(unsigned v) : s(std::to_string(v)) {}
  String(long v) : s(std::to_string(v)) {}
  String(unsigned long v) : s(std::to_string(v)) {}
  String(long long v) : s(std::to_string(v)) {}
  String(float v, unsigned dec = 2) { char b[64]; snprintf(b, sizeof b, "%.*f", dec, (double)v); s = b; }
  String(double v, unsigned dec = 2) { char b[340]; snprintf(b, sizeof b, "%.*f", dec, v); s = b; }
  unsigned length() const { return (unsigned)strlen(s.c_str()); }   // embedded NULs end it, like a C string
  const char* c_str() const { return s.c_str(); }
  char operator[](unsigned i) const { return i < s.size() ? s[i] : (char)0; }
  char& operator[](unsigned i) { static char dummy; if (i >= s.size()) { dummy = 0; return dummy; } return s[i]; }
  String& operator+=(const String& o) { s += o.s; return *this; }
  String& operator+=(const char* c) { if (c) s += c; return *this; }
  String& operator+=(char c) { s += c; return *this; }
  String& operator+=(unsigned char v) { s += std::to_string((unsigned)v); return *this; }   // a number, as in Arduino
  String& operator+=(int v) { s += std::to_string(v); return *this; }
  String& operator+=(unsigned v) { s += std::to_string(v); return *this; }
  String& operator+=(long v) { s += std::to_string(v); return *this; }
  String& operator+=(unsigned long v) { s += std::to_string(v); return *this; }
  String& operator+=(float v) { *this += String(v); return *this; }
  bool operator==(const String& o) const { return s == o.s; }
  bool operator==(const char* c) const { return s == (c ? c : ""); }
  bool operator!=(const String& o) const { return s != o.s; }
  bool operator!=(const char* c) const { return !(*this == c); }
  int indexOf(char c, unsigned from = 0) const { if (from >= s.size()) return -1; auto p = s.find(c, from); return p == std::string::npos ? -1 : (int)p; }
  int indexOf(const String& c, unsigned from = 0) const { if (from > s.size()) return -1; auto p = s.find(c.s, from); return p == std::string::npos ? -1 : (int)p; }
  int indexOf(const char* c) const { return indexOf(String(c)); }
  int lastIndexOf(char c) const { auto p = s.rfind(c); return p == std::string::npos ? -1 : (int)p; }
  String substring(unsigned a) const { return a >= s.size() ? String() : String(s.substr(a)); }
  String substring(unsigned a, unsigned b) const { if (a > b) std::swap(a, b); if (a >= s.size()) return String(); if (b > s.size()) b = s.size(); return String(s.substr(a, b - a)); }
  void replace(const String& f, const String& t) { if (f.s.empty()) return; size_t p = 0; while ((p = s.find(f.s, p)) != std::string::npos) { s.replace(p, f.s.size(), t.s); p += t.s.size(); } }
  void trim() { size_t a = 0, b = s.size(); while (a < b && isspace((unsigned char)s[a])) a++; while (b > a && isspace((unsigned char)s[b - 1])) b--; s = s.substr(a, b - a); }
  long toInt() const { return atol(s.c_str()); }
  float toFloat() const { return (float)atof(s.c_str()); }
  bool startsWith(const String& p, unsigned o) const { return o + p.s.size() <= s.size() && s.compare(o, p.s.size(), p.s) == 0; }
  bool startsWith(const String& p) const { return s.compare(0, p.s.size(), p.s) == 0 && s.size() >= p.s.size(); }
  bool equalsIgnoreCase(const String& o) const { if (s.size() != o.s.size()) return false; for (size_t i = 0; i < s.size(); i++) if (tolower((unsigned char)s[i]) != tolower((unsigned char)o.s[i])) return false; return true; }
  bool concat(const String& o){s+=o.s;return true;} bool concat(char c){s+=c;return true;} bool concat(const char*c){s+=c;return true;}
  void reserve(size_t n){s.reserve(n);} bool isEmpty()const{return s.empty();} void toLowerCase(){for(auto&c:s)c=tolower((unsigned char)c);} void toUpperCase(){for(auto&c:s)c=toupper((unsigned char)c);}
  bool endsWith(const String&p)const{return s.size()>=p.s.size()&&!s.compare(s.size()-p.s.size(),p.s.size(),p.s);}
  std::string::iterator begin(){return s.begin();} std::string::iterator end(){return s.end();} std::string::const_iterator begin()const{return s.begin();} std::string::const_iterator end()const{return s.end();}
  void remove(unsigned i) { if (i < s.size()) s.erase(i); }
  void remove(unsigned i, unsigned n) { if (i < s.size()) s.erase(i, n); }
};
inline String operator+(const String& a, const String& b) { String r = a; r += b; return r; }
inline String operator+(const String& a, const char* b) { String r = a; r += b; return r; }
inline String operator+(const char* a, const String& b) { String r(a); r += b; return r; }
inline String operator+(const String& a, char b) { String r = a; r += b; return r; }
inline String operator+(const String& a, unsigned b) { String r = a; r += b; return r; }
inline String operator+(const String& a, long b) { String r = a; r += b; return r; }
inline String operator+(const String& a, unsigned long b) { String r = a; r += b; return r; }
inline String operator+(const String& a, int b) { String r = a; r += b; return r; }
inline String operator+(const String& a, unsigned char b) { String r = a; r += b; return r; }

