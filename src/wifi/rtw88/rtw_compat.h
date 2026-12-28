// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Lo minimo que necesitan los fuentes portados de rtw88 fuera de Linux: tipos,
// campos de bits en little-endian, esperas acotadas y trabajos diferidos.
// Escrito para AnyLink 360; aqui no hay codigo del nucleo ni de mac80211.
//
// Todo rtw88 corre en un solo hilo (el del Wi-Fi), asi que no hay cerrojos.

#include "../wifi_bytes.h"
#include <string.h>
#include <stddef.h>
#include <stdlib.h>

#ifdef _MSC_VER
#pragma warning(disable : 4018 4100 4101 4102 4127 4146 4189 4244 4245 4267 4305 4309 4389 4505 4554 4800 4805)
#endif

// Las estructuras con campos de bits llevan las dos variantes, como en Linux.
#ifdef _XBOX
#pragma bitfield_order(msb_to_lsb)
#else
#define __LITTLE_ENDIAN 1234
#endif

typedef signed short s16;
typedef signed int s32;
typedef signed long long s64;

#undef min
#undef max
#undef BIT
#undef min_t
#undef max_t

// ---------------------------------------------------------------------------
// Enteros little-endian. Son estructuras y no u16/u32 para que olvidar una
// conversion sea un error de compilacion y no un fallo solo visible en consola.
// ---------------------------------------------------------------------------
struct __le16 { u16 raw; };
struct __le32 { u32 raw; };

#ifdef _XBOX
inline u16 rtw_swab16_be(u16 v) { return _byteswap_ushort(v); }
inline u32 rtw_swab32_be(u32 v) { return _byteswap_ulong(v); }
#else
inline u16 rtw_swab16_be(u16 v) { return v; }
inline u32 rtw_swab32_be(u32 v) { return v; }
#endif

inline u16 le16_to_cpu(__le16 v) { return rtw_swab16_be(v.raw); }
inline u32 le32_to_cpu(__le32 v) { return rtw_swab32_be(v.raw); }
inline __le16 cpu_to_le16(u32 v) { __le16 r; r.raw = rtw_swab16_be(static_cast<u16>(v)); return r; }
inline __le32 cpu_to_le32(u32 v) { __le32 r; r.raw = rtw_swab32_be(v); return r; }
inline u16 le16_to_cpup(const __le16* p) { return le16_to_cpu(*p); }
inline u32 le32_to_cpup(const __le32* p) { return le32_to_cpu(*p); }
inline __le32 operator|(__le32 a, __le32 b) { a.raw |= b.raw; return a; }
inline __le32& operator|=(__le32& a, __le32 b) { a.raw |= b.raw; return a; }

// ---------------------------------------------------------------------------
// Bits
// ---------------------------------------------------------------------------
#define BIT(n) (1UL << (n))
#define BIT_ULL(n) (1ULL << (n))
#define GENMASK(h, l) ((0xffffffffUL >> (31 - (h))) & (0xffffffffUL << (l)))
#define GENMASK_ULL(h, l) ((~0ULL >> (63 - (h))) & (~0ULL << (l)))
// El bit mas bajo de la mascara: multiplicar o dividir por el equivale a desplazar.
#define RTW_LSB(m) ((m) & (~(m) + 1))
#define FIELD_GET(m, v) (((v) & (m)) / RTW_LSB(m))
#define FIELD_PREP(m, v) (((v) * RTW_LSB(m)) & (m))
#define u8_get_bits(v, m) static_cast<u8>(((v) & (m)) / RTW_LSB(m))
#define u16_get_bits(v, m) static_cast<u16>(((v) & (m)) / RTW_LSB(m))
#define u32_get_bits(v, m) static_cast<u32>(((v) & (m)) / RTW_LSB(m))
#define u8_encode_bits(v, m) static_cast<u8>((static_cast<u32>(v) * RTW_LSB(m)) & (m))
#define u32_encode_bits(v, m) static_cast<u32>((static_cast<u32>(v) * RTW_LSB(m)) & (m))
#define le32_encode_bits(v, m) cpu_to_le32(u32_encode_bits(v, m))
#define le32_get_bits(v, m) u32_get_bits(le32_to_cpu(v), m)
#define le16_get_bits(v, m) u32_get_bits(static_cast<u32>(le16_to_cpu(v)), m)

inline void u32p_replace_bits(u32* p, u32 v, u32 m) { *p = (*p & ~m) | u32_encode_bits(v, m); }
inline void u8p_replace_bits(u8* p, u32 v, u32 m) { *p = static_cast<u8>((*p & ~m) | u32_encode_bits(v, m)); }
void le32p_replace_bits(__le32* p, u32 v, u32 m);

u32 rtw_ffs0(u32 v);   // indice del bit mas bajo; v != 0
u32 rtw_fls(u32 v);    // indice del bit mas alto + 1; 0 si v == 0
#define __ffs(v) rtw_ffs0(v)
#define __fls(v) (rtw_fls(v) - 1)
#define hweight8(v) rtw_popcount(static_cast<u8>(v))
u32 rtw_popcount(u32 v);

#define BITS_TO_LONGS(n) (((n) + 31) / 32)
#define DECLARE_BITMAP(name, bits) u32 name[BITS_TO_LONGS(bits)]
inline void set_bit(u32 n, u32* m) { m[n / 32] |= BIT(n % 32); }
inline void clear_bit(u32 n, u32* m) { m[n / 32] &= ~BIT(n % 32); }
inline bool test_bit(u32 n, const u32* m) { return ((m[n / 32] >> (n % 32)) & 1) != 0; }
inline bool test_and_clear_bit(u32 n, u32* m) { bool r = test_bit(n, m); clear_bit(n, m); return r; }
u32 find_next_zero_bit(const u32* m, u32 size, u32 from);
#define find_first_zero_bit(m, size) find_next_zero_bit(m, size, 0)

// ---------------------------------------------------------------------------
// Aritmetica
// ---------------------------------------------------------------------------
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define DIV_ROUND_UP(n, d) (((n) + (d) - 1) / (d))
#define round_up(n, d) (DIV_ROUND_UP(n, d) * (d))
#define min_t(t, a, b) rtw_min<t>(static_cast<t>(a), static_cast<t>(b))
#define max_t(t, a, b) rtw_max<t>(static_cast<t>(a), static_cast<t>(b))
#define clamp_t(t, v, lo, hi) min_t(t, max_t(t, v, lo), hi)
template <class T> inline T rtw_min(T a, T b) { return a < b ? a : b; }
template <class T> inline T rtw_max(T a, T b) { return a > b ? a : b; }
#define min(a, b) ((a) < (b) ? (a) : (b))
#define max(a, b) ((a) > (b) ? (a) : (b))
#define min3(a, b, c) min(min(a, b), c)
#define max3(a, b, c) max(max(a, b), c)
#define DIV_ROUND_CLOSEST(n, d) (((n) + (d) / 2) / (d))   // solo sin signo
#define bcd2bin(v) (((v) & 0x0f) + ((v) >> 4) * 10)
#define clamp(v, lo, hi) min(max(v, lo), hi)
#define abs_diff(a, b) ((a) > (b) ? (a) - (b) : (b) - (a))
#define swap(a, b) rtw_swap(a, b)
template <class T> inline void rtw_swap(T& a, T& b) { T t = a; a = b; b = t; }
#ifndef S8_MAX
#define S8_MAX 127
#endif
#ifndef S8_MIN
#define S8_MIN (-128)
#endif
#ifndef U8_MAX
#define U8_MAX 255
#endif

// Media exponencial en coma fija: nueva = vieja + (muestra - vieja) / peso.
#define DECLARE_EWMA(name, precision, weight)                                          \
    struct ewma_##name { u32 fixed; };                                                 \
    inline void ewma_##name##_init(struct ewma_##name* e) { e->fixed = 0; }            \
    inline u32 ewma_##name##_read(const struct ewma_##name* e) { return e->fixed >> (precision); } \
    inline void ewma_##name##_add(struct ewma_##name* e, u32 v) {                      \
        const u32 s = v << (precision);                                                \
        e->fixed = e->fixed ? (e->fixed * ((weight) - 1) + s) / (weight) : s;          \
    }

#define container_of(p, type, member) reinterpret_cast<type*>(reinterpret_cast<u8*>(p) - offsetof(type, member))
#define BUILD_BUG_ON(c) typedef char rtw_static_check[(c) ? -1 : 1]
#define fallthrough
#define HZ 1000
#define round_jiffies_relative(x) (x)
#define msecs_to_jiffies(x) (x)
#define likely(x) (x)
#define unlikely(x) (x)
#define __nonstring
#define __aligned(n)
#define __func__ __FUNCTION__

#undef EINVAL
#undef EIO
#undef EBUSY
#undef ENOMEM
#undef ENOENT
#undef ENODEV
#undef ENOTSUPP
#undef EOPNOTSUPP
#undef ETIMEDOUT
#undef EALREADY
#define EIO 5
#define ENOENT 2
#define ENOMEM 12
#define EBUSY 16
#define ENODEV 19
#define EINVAL 22
#define EALREADY 114
#define ENOTSUPP 95
#define EOPNOTSUPP 95
#define ETIMEDOUT 110

#define offsetofend(type, member) (offsetof(type, member) + sizeof(((type*)0)->member))
#define ETH_ALEN 6
#define IEEE80211_NUM_ACS 4
inline void ether_addr_copy(u8* d, const u8* s) { memcpy(d, s, ETH_ALEN); }
inline void eth_zero_addr(u8* d) { memset(d, 0, ETH_ALEN); }
inline void eth_broadcast_addr(u8* d) { memset(d, 0xFF, ETH_ALEN); }
inline bool ether_addr_equal(const u8* a, const u8* b) { return memcmp(a, b, ETH_ALEN) == 0; }
inline bool is_multicast_ether_addr(const u8* a) { return (a[0] & 1) != 0; }
bool is_valid_ether_addr(const u8* a);

// ---------------------------------------------------------------------------
// Tiempo y registro: los pone quien aloja el driver (consola o prueba).
// ---------------------------------------------------------------------------
struct rtw_dev;

void* rtw_alloc(u32 size);      // NULL si no hay memoria
void rtw_free(void* p);         // admite NULL
u32 rtw_now_ms(void);
void rtw_delay_us(u32 us);      // corto: gira o cede segun el plazo
void rtw_log(const char* fmt, ...);
void rtw_log_error(const char* fmt, ...);
#define udelay(us) rtw_delay_us(us)
#define mdelay(ms) rtw_delay_us((ms) * 1000)
#define msleep(ms) rtw_delay_us((ms) * 1000)
#define usleep_range(a, b) rtw_delay_us(a)
#define fsleep(us) rtw_delay_us(us)

// Sondeo acotado. El transporte marca `dead` al desconectar o al encadenar
// errores, y entonces no se agota el plazo.
#define RTW_POLL(ret, val, read, cond, sleep_us, timeout_us)                        \
    do {                                                                            \
        const u32 poll_start_ = rtw_now_ms();                                       \
        const u32 poll_max_ = (timeout_us) / 1000 + 2;                              \
        for (;;) {                                                                  \
            (val) = (read);                                                         \
            if (cond) { (ret) = 0; break; }                                         \
            if (rtw_io_dead(rtwdev) || rtw_now_ms() - poll_start_ > poll_max_) {    \
                (ret) = -ETIMEDOUT; break;                                          \
            }                                                                       \
            rtw_delay_us(sleep_us);                                                 \
        }                                                                           \
    } while (0)
#define RTW_POLL_VOID(val, read, cond, sleep_us, timeout_us)                        \
    do { int poll_ret_; RTW_POLL(poll_ret_, val, read, cond, sleep_us, timeout_us); (void)poll_ret_; } while (0)

// Restos del original con un solo valor posible aqui: siempre es USB.
enum { RTW_HCI_TYPE_PCIE, RTW_HCI_TYPE_USB, RTW_HCI_TYPE_SDIO };
#define rtw_hci_type(rtwdev) RTW_HCI_TYPE_USB
#define RTW_USB_SUPER_SPEED false   // la consola es USB 2.0
#define rtw_hci_setup(rtwdev) 0     // en USB son funciones vacias
#define rtw_hci_start(rtwdev) 0
#define rtw_hci_stop(rtwdev) ((void)0)
#define REG_SND_PTCL_CTRL 0x0718
#define BIT_DIS_CHK_VHTSIGB_CRC BIT(6)
bool rtw_regd_srrc(struct rtw_dev* rtwdev);
u8 rtw_regd_get(struct rtw_dev* rtwdev);
bool rtw_regd_has_alt(u8 regd, u8* regd_alt);

// Trabajo diferido: lo ejecuta rtw_run_works() desde el hilo del Wi-Fi.
struct rtw_delayed_work {
    void (*fn)(struct rtw_dev* rtwdev);
    u32 due;
    bool armed;
};
inline void rtw_queue_work(struct rtw_delayed_work* w, u32 delayMs) {
    if (w->armed) return;           // como en Linux: si ya esta en cola, no se mueve
    w->due = rtw_now_ms() + delayMs;
    w->armed = true;
}
inline void rtw_cancel_work(struct rtw_delayed_work* w) { w->armed = false; }

// ---------------------------------------------------------------------------
// Depuracion. rtw_dbg desaparece al compilar: sus textos no caben en la imagen.
// ---------------------------------------------------------------------------
#define rtw_dbg(...) ((void)0)
#define rtw_info(rtwdev, ...) rtw_log(__VA_ARGS__)
#define rtw_warn(rtwdev, ...) rtw_log(__VA_ARGS__)
#define rtw_err(rtwdev, ...) rtw_log_error(__VA_ARGS__)
inline bool rtw_warn_if(bool c, int line) { if (c) rtw_log("aviso interno, linea %d", line); return c; }
#define WARN(c, ...) rtw_warn_if(!!(c), __LINE__)
#define WARN_ON(c) rtw_warn_if(!!(c), __LINE__)

// ---------------------------------------------------------------------------
// Lo que el driver sabe del punto de acceso y de su interfaz de estacion.
// ---------------------------------------------------------------------------
struct rtw_peer_caps {
    u8 addr[ETH_ALEN];
    bool ht;
    bool vht;
    u16 ht_cap;          // campo HT Capabilities Info
    u8 ht_ampdu_factor;
    u8 ht_rx_mask[4];    // MCS que recibe, un byte por flujo
    u32 vht_cap;
    u16 vht_rx_map;
    u32 supp_rates;      // en orden CCK 1,2,5.5,11 y OFDM 6..54 (en 5 GHz, solo OFDM)
    u8 bw;               // enum rtw_bandwidth
};
enum {
    RTW_HT_CAP_LDPC = 0x0001, RTW_HT_CAP_SGI_20 = 0x0020, RTW_HT_CAP_SGI_40 = 0x0040, RTW_HT_CAP_RX_STBC = 0x0300,
    RTW_VHT_CAP_RXLDPC = 0x0010, RTW_VHT_CAP_SGI_80 = 0x0020, RTW_VHT_CAP_RXSTBC = 0x0700,
    RTW_VHT_CAP_AMPDU_EXP = 0x03800000
};

// void* a su tipo sin escribirlo dos veces (en C la conversion es implicita).
struct rtw_const_ptr {
    const void* p;
    template <class T> operator const T*() const { return static_cast<const T*>(p); }
};
inline rtw_const_ptr rtw_any(const void* p) { rtw_const_ptr r; r.p = p; return r; }
#define RTW_TBL_DATA(tbl) rtw_any((tbl)->data)
