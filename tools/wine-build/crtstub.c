/* CRT init-section markers for Wine's DllMainCRTStartup; also runs C++ dynamic initializers. */
typedef void (__cdecl *PVFV)(void);
typedef int (__cdecl *PIFV)(void);
#pragma section(".CRT$XIA", read)
#pragma section(".CRT$XIY", read)
#pragma section(".CRT$XIZ", read)
#pragma section(".CRT$XCA", read)
#pragma section(".CRT$XCZ", read)
#pragma section(".CRT$XTA", read)
#pragma section(".CRT$XTZ", read)
__declspec(allocate(".CRT$XIA")) PIFV __xi_a[] = { 0 };
__declspec(allocate(".CRT$XIZ")) PIFV __xi_z[] = { 0 };
__declspec(allocate(".CRT$XCA")) PVFV __xc_a[] = { 0 };
__declspec(allocate(".CRT$XCZ")) PVFV __xc_z[] = { 0 };
__declspec(allocate(".CRT$XTA")) PVFV __xt_a[] = { 0 };
__declspec(allocate(".CRT$XTZ")) PVFV __xt_z[] = { 0 };
static int __cdecl run_xc(void) { for (PVFV* p = __xc_a; p < __xc_z; ++p) if (*p) (*p)(); return 0; }
__declspec(allocate(".CRT$XIY")) PIFV __xi_y[] = { run_xc };
