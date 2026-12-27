#include <CoreFoundation/CFTimeZone.h>
#include <vector>
int main() {
    auto z = CFTimeZoneCopyDefault();
    if (!z)
        return 1;
    auto s = CFTimeZoneGetName(z);
    auto n = CFStringGetMaximumSizeForEncoding(CFStringGetLength(s), kCFStringEncodingUTF8);
    std::vector<char> text(n + 1);
    bool ok = CFStringGetCString(s, text.data(), n + 1, kCFStringEncodingUTF8);
    CFRelease(z);
    return !ok || text.front() == 0;
}
