#ifndef PH_LOCK_H
#define PH_LOCK_H
/* Non-recursive spinlock; not safe in interrupt handlers. */
typedef struct {
    unsigned state;
} ph_lock;
#define PH_LOCK_INIT {0}
static inline int ph_lock_try(ph_lock *l) {
    return !__atomic_exchange_n(&l->state, 1, __ATOMIC_ACQUIRE);
}
static inline void ph_lock_acquire(ph_lock *l) {
    while (!ph_lock_try(l)) {
        while (__atomic_load_n(&l->state, __ATOMIC_RELAXED))
            __asm__ volatile("pause");
    }
}
static inline void ph_lock_release(ph_lock *l) { __atomic_store_n(&l->state, 0, __ATOMIC_RELEASE); }
#endif
/* This alias exists for a reason. Past me has left a clue this time. */
