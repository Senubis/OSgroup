#include <proc.h>
#include <kmalloc.h>
#include <string.h>
#include <sync.h>
#include <pmm.h>
#include <error.h>
#include <sched.h>
#include <elf.h>
#include <vmm.h>
#include <trap.h>
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <unistd.h>
#include <sbi.h>

/* ------------- process/thread mechanism design&implementation -------------
(an simplified Linux process/thread mechanism )
introduction:
  ucore implements a simple process/thread mechanism. process contains the independent memory sapce, at least one threads
for execution, the kernel data(for management), processor state (for context switch), files(in lab6), etc. ucore needs to
manage all these details efficiently. In ucore, a thread is just a special kind of process(share process's memory).
------------------------------
process state       :     meaning               -- reason
    PROC_UNINIT     :   uninitialized           -- alloc_proc
    PROC_SLEEPING   :   sleeping                -- try_free_pages, do_wait, do_sleep
    PROC_RUNNABLE   :   runnable(maybe running) -- proc_init, wakeup_proc,
    PROC_ZOMBIE     :   almost dead             -- do_exit

-----------------------------
process state changing:

  alloc_proc                                 RUNNING
      +                                   +--<----<--+
      +                                   + proc_run +
      V                                   +-->---->--+
PROC_UNINIT -- proc_init/wakeup_proc --> PROC_RUNNABLE -- try_free_pages/do_wait/do_sleep --> PROC_SLEEPING --
                                           A      +                                                           +
                                           |      +--- do_exit --> PROC_ZOMBIE                                +
                                           +                                                                  +
                                           -----------------------wakeup_proc----------------------------------
-----------------------------
process relations
parent:           proc->parent  (proc is children)
children:         proc->cptr    (proc is parent)
older sibling:    proc->optr    (proc is younger sibling)
younger sibling:  proc->yptr    (proc is older sibling)
-----------------------------
related syscall for process:
SYS_exit        : process exit,                           -->do_exit
SYS_fork        : create child process, dup mm            -->do_fork-->wakeup_proc
SYS_wait        : wait process                            -->do_wait
SYS_exec        : after fork, process execute a program   -->load a program and refresh the mm
SYS_clone       : create child thread                     -->do_fork-->wakeup_proc
SYS_yield       : process flag itself need resecheduling, -- proc->need_sched=1, then scheduler will rescheule this process
SYS_sleep       : process sleep                           -->do_sleep
SYS_kill        : kill process                            -->do_kill-->proc->flags |= PF_EXITING
                                                                 -->wakeup_proc-->do_wait-->do_exit
SYS_getpid      : get the process's pid

*/

// the process set's list
list_entry_t proc_list;

#define HASH_SHIFT 10
#define HASH_LIST_SIZE (1 << HASH_SHIFT)
#define pid_hashfn(x) (hash32(x, HASH_SHIFT))

// has list for process set based on pid
static list_entry_t hash_list[HASH_LIST_SIZE];

// idle proc
struct proc_struct *idleproc = NULL;
// init proc
struct proc_struct *initproc = NULL;
// current proc
struct proc_struct *current = NULL;

static int nr_process = 0;

void kernel_thread_entry(void);
void forkrets(struct trapframe *tf);
void switch_to(struct context *from, struct context *to);
void check_sync(void);

//lab4 请补充你在lab4中的代码

//lab5 function2 2411356 update alloc_proc
// alloc_proc - allocate a proc_struct and initialize every field
static struct proc_struct *
alloc_proc(void)
{
    struct proc_struct *proc = kmalloc(sizeof(struct proc_struct));
    if (proc != NULL)
    {
        proc->state = PROC_UNINIT;
        proc->pid = -1;
        proc->runs = 0;
        proc->kstack = 0;
        proc->need_resched = 0;
        proc->parent = NULL;
        proc->mm = NULL;
        memset(&(proc->context), 0, sizeof(struct context));
        proc->tf = NULL;
        proc->pgdir = boot_pgdir_pa;
        proc->flags = 0;
        proc->exit_code = 0;
        proc->wait_state = 0;
        proc->cptr = proc->yptr = proc->optr = NULL;
        memset(proc->name, 0, sizeof(proc->name));
        list_init(&(proc->list_link));
        list_init(&(proc->hash_link));

        //lab6 function1-1 2411356 update alloc_proc
        proc->rq = NULL;
        list_init(&proc->run_link);
        proc->time_slice = 0;
        skew_heap_init(&proc->lab6_run_pool);
        proc->lab6_stride = 0;
        proc->lab6_priority = 1;
        proc->cfs_vruntime = 0;
        proc->cfs_exec_start = 0;
        proc->sjf_burst_estimate = 0;
    }
    return proc;
}


// set_proc_name - set the name of proc
char *
set_proc_name(struct proc_struct *proc, const char *name)
{
    memset(proc->name, 0, sizeof(proc->name));
    return strncpy(proc->name, name, PROC_NAME_LEN);
}

// get_proc_name - get the name of proc
char *
get_proc_name(struct proc_struct *proc)
{
    static char name[PROC_NAME_LEN + 1];
    memset(name, 0, sizeof(name));
    return memcpy(name, proc->name, PROC_NAME_LEN);
}

// set_links - set the relation links of process
static void
set_links(struct proc_struct *proc)
{
    list_add(&proc_list, &(proc->list_link));
    proc->yptr = NULL;
    if ((proc->optr = proc->parent->cptr) != NULL)
    {
        proc->optr->yptr = proc;
    }
    proc->parent->cptr = proc;
    nr_process++;
}

// remove_links - clean the relation links of process
static void
remove_links(struct proc_struct *proc)
{
    list_del(&(proc->list_link));
    if (proc->optr != NULL)
    {
        proc->optr->yptr = proc->yptr;
    }
    if (proc->yptr != NULL)
    {
        proc->yptr->optr = proc->optr;
    }
    else
    {
        proc->parent->cptr = proc->optr;
    }
    nr_process--;
}

// get_pid - alloc a unique pid for process
static int
get_pid(void)
{
    static_assert(MAX_PID > MAX_PROCESS);
    struct proc_struct *proc;
    list_entry_t *list = &proc_list, *le;
    static int next_safe = MAX_PID, last_pid = MAX_PID;
    if (++last_pid >= MAX_PID)
    {
        last_pid = 1;
        goto inside;
    }
    if (last_pid >= next_safe)
    {
    inside:
        next_safe = MAX_PID;
    repeat:
        le = list;
        while ((le = list_next(le)) != list)
        {
            proc = le2proc(le, list_link);
            if (proc->pid == last_pid)
            {
                if (++last_pid >= next_safe)
                {
                    if (last_pid >= MAX_PID)
                    {
                        last_pid = 1;
                    }
                    next_safe = MAX_PID;
                    goto repeat;
                }
            }
            else if (proc->pid > last_pid && next_safe > proc->pid)
            {
                next_safe = proc->pid;
            }
        }
    }
    return last_pid;
}






// forkret -- the first kernel entry point of a new thread/process
// NOTE: the addr of forkret is setted in copy_thread function
//       after switch_to, the current proc will execute here.
static void
forkret(void)
{
    forkrets(current->tf);
}

// hash_proc - add proc into proc hash_list
static void
hash_proc(struct proc_struct *proc)
{
    list_add(hash_list + pid_hashfn(proc->pid), &(proc->hash_link));
}

// unhash_proc - delete proc from proc hash_list
static void
unhash_proc(struct proc_struct *proc)
{
    list_del(&(proc->hash_link));
}

// find_proc - find proc frome proc hash_list according to pid
struct proc_struct *
find_proc(int pid)
{
    if (0 < pid && pid < MAX_PID)
    {
        list_entry_t *list = hash_list + pid_hashfn(pid), *le = list;
        while ((le = list_next(le)) != list)
        {
            struct proc_struct *proc = le2proc(le, hash_link);
            if (proc->pid == pid)
            {
                return proc;
            }
        }
    }
    return NULL;
}

//lab5 function2 2411356 update kernel_thread
// kernel_thread - build the initial trapframe and create a kernel thread
int
kernel_thread(int (*fn)(void *), void *arg, uint32_t clone_flags)
{
    struct trapframe tf;
    memset(&tf, 0, sizeof(struct trapframe));
    tf.gpr.s0 = (uintptr_t)fn;
    tf.gpr.s1 = (uintptr_t)arg;
    tf.status = (read_csr(sstatus) | SSTATUS_SPP | SSTATUS_SPIE) & ~SSTATUS_SIE;
    tf.epc = (uintptr_t)kernel_thread_entry;
    return do_fork(clone_flags | CLONE_VM, 0, &tf);
}


// setup_kstack - alloc pages with size KSTACKPAGE as process kernel stack
static int
setup_kstack(struct proc_struct *proc)
{
    struct Page *page = alloc_pages(KSTACKPAGE);
    if (page != NULL)
    {
        proc->kstack = (uintptr_t)page2kva(page);
        return 0;
    }
    return -E_NO_MEM;
}

// put_kstack - free the memory space of process kernel stack
static void
put_kstack(struct proc_struct *proc)
{
    free_pages(kva2page((void *)(proc->kstack)), KSTACKPAGE);
}

// setup_pgdir - alloc one page as PDT
static int
setup_pgdir(struct mm_struct *mm)
{
    struct Page *page;
    if ((page = alloc_page()) == NULL)
    {
        return -E_NO_MEM;
    }
    pde_t *pgdir = page2kva(page);
    memcpy(pgdir, boot_pgdir_va, PGSIZE);

    mm->pgdir = pgdir;
    return 0;
}

// put_pgdir - free the memory space of PDT
static void
put_pgdir(struct mm_struct *mm)
{
    free_page(kva2page(mm->pgdir));
}

//lab5 function3 2412979 update copy_mm
static int
copy_mm(uint32_t clone_flags, struct proc_struct *proc)
{
    struct mm_struct *source = current->mm;
    if (source == NULL)
    {
        return 0;
    }

    struct mm_struct *mm = source;
    if (!(clone_flags & CLONE_VM))
    {
        mm = mm_create();
        if (mm == NULL)
        {
            return -E_NO_MEM;
        }

        int ret = setup_pgdir(mm);
        if (ret != 0)
        {
            mm_destroy(mm);
            return ret;
        }

        lock_mm(source);
        ret = dup_mmap(mm, source);
        unlock_mm(source);
        if (ret != 0)
        {
            exit_mmap(mm);
            put_pgdir(mm);
            mm_destroy(mm);
            return ret;
        }
    }

    mm_count_inc(mm);
    proc->mm = mm;
    proc->pgdir = PADDR(mm->pgdir);
    return 0;
}

static void
copy_thread(struct proc_struct *proc, uintptr_t stack, const struct trapframe *tf)
{
    uintptr_t stack_top = proc->kstack + KSTACKSIZE;
    proc->tf = (struct trapframe *)stack_top - 1;
    *proc->tf = *tf;
    proc->tf->gpr.a0 = 0;
    proc->tf->gpr.sp = stack;
    if (stack == 0 && (tf->status & SSTATUS_SPP))
    {
        // Keep the initial frame above the live kernel stack for kernel_execve.
        proc->tf->gpr.sp = (uintptr_t)proc->tf;
    }
    proc->context.ra = (uintptr_t)forkret;
    proc->context.sp = (uintptr_t)proc->tf;
}

//lab5 function2 2411356
//建立新的页表和用户栈，装入代码段与数据段
//把trapframe配置成一个可以从用户入口地址开始执行的状态。
static int load_icode(unsigned char *binary, size_t size)
{
    struct elfhdr elf;
    if (size < sizeof(elf))
    {
        return -E_INVAL_ELF;
    }
    memcpy(&elf, binary, sizeof(elf));
    if (elf.e_magic != ELF_MAGIC || elf.e_elf[0] != 2 || elf.e_elf[1] != 1 ||
        elf.e_elf[2] != 1 || elf.e_type != 2 || elf.e_machine != 243 ||
        elf.e_version != 1 || elf.e_ehsize != sizeof(elf) ||
        elf.e_phentsize != sizeof(struct proghdr) || elf.e_phoff < sizeof(elf) ||
        elf.e_phoff > size || elf.e_phnum > (size - elf.e_phoff) / elf.e_phentsize ||
        (elf.e_entry & 1))
    {
        return -E_INVAL_ELF;
    }

    struct mm_struct *mm = mm_create();//准备新的内存空间
    if (mm == NULL)
    {
        return -E_NO_MEM;
    }
    int ret = setup_pgdir(mm);//准备页表
    if (ret != 0)
    {
        goto destroy_mm;
    }

    bool executable_entry = 0;
    uintptr_t stack_base = USTACKTOP - USTACKSIZE;
    for (size_t i = 0; i < elf.e_phnum; i++)
    {
        struct proghdr ph;
        memcpy(&ph, binary + elf.e_phoff + i * sizeof(ph), sizeof(ph));
        if (ph.p_type != ELF_PT_LOAD)
        {
            continue;
        }
        ret = -E_INVAL_ELF;
        if (ph.p_filesz > ph.p_memsz || ph.p_offset > size ||
            ph.p_filesz > size - ph.p_offset)
        {
            goto unmap;
        }
        if (ph.p_memsz == 0)
        {
            continue;
        }
        if (ph.p_va < USERBASE || ph.p_va >= stack_base ||
            ph.p_memsz > stack_base - ph.p_va)
        {
            goto unmap;
        }

        uint32_t flags = 0, perm = PTE_U;
        if (ph.p_flags & ELF_PF_R)
        {
            flags |= VM_READ;
            perm |= PTE_R;
        }
        if (ph.p_flags & ELF_PF_W)
        {
            // Sv39 requires R whenever W is set.
            flags |= VM_READ | VM_WRITE;
            perm |= PTE_R | PTE_W;
        }
        if (ph.p_flags & ELF_PF_X)
        {
            flags |= VM_EXEC;
            perm |= PTE_X;
        }
        if (flags == 0)
        {
            goto unmap;
        }

        struct vma_struct *vma;
        ret = mm_map(mm, ph.p_va, ph.p_memsz, flags, &vma);//登记虚拟内存区域
        if (ret != 0)
        {
            ret = ret == -E_INVAL ? -E_INVAL_ELF : ret;
            goto unmap;
        }
        if ((flags & VM_EXEC) && ph.p_va <= elf.e_entry &&
            elf.e_entry - ph.p_va < ph.p_filesz)
        {
            executable_entry = 1;
        }

        uintptr_t file_end = ph.p_va + ph.p_filesz;
        for (uintptr_t addr = vma->vm_start; addr < vma->vm_end; addr += PGSIZE)
        {
            struct Page *page = pgdir_alloc_page(mm->pgdir, addr, perm);//分配页并建立映射
            if (page == NULL)
            {
                ret = -E_NO_MEM;
                goto unmap;
            }
            unsigned char *dst = page2kva(page);
            memset(dst, 0, PGSIZE);//清零整页
            uintptr_t start = addr < ph.p_va ? ph.p_va : addr;
            uintptr_t end = addr + PGSIZE < file_end ? addr + PGSIZE : file_end;
            if (start < end)
            {
                memcpy(dst + (start - addr),
                       binary + ph.p_offset + (start - ph.p_va), end - start);//填内容，只拷贝这页与文件数据重叠的部分
            }
        }
    }
    if (!executable_entry)
    {
        ret = -E_INVAL_ELF;
        goto unmap;
    }

    ret = mm_map(mm, stack_base, USTACKSIZE, VM_READ | VM_WRITE | VM_STACK, NULL);
    if (ret != 0)
    {
        goto unmap;
    }
    // This lab has no demand pager. Map the usable stack and leave its guard page absent.
    for (uintptr_t addr = stack_base + PGSIZE; addr < USTACKTOP; addr += PGSIZE)
    {
        struct Page *page = pgdir_alloc_page(mm->pgdir, addr, PTE_U | PTE_R | PTE_W);
        if (page == NULL)
        {
            ret = -E_NO_MEM;
            goto unmap;
        }
        memset(page2kva(page), 0, PGSIZE);
    }

    struct trapframe *tf = current->tf;
    memset(tf, 0, sizeof(*tf));
    tf->gpr.sp = USTACKTOP;//指定用户态后用的栈顶
    tf->epc = elf.e_entry;//进用户态后执行的入口地址
    // 设置 tf->status 时清除 SSTATUS_SPP，让 sret 进入 U 态
    // 更新 current->pgdir 后切换页表
    tf->status = (read_csr(sstatus) | SSTATUS_SPIE | SSTATUS_SUM) &
                 ~(SSTATUS_SPP | SSTATUS_SIE);
    mm_count_inc(mm);
    current->mm = mm;
    current->pgdir = PADDR(mm->pgdir);
    lsatp(current->pgdir);
    flush_tlb();
    asm volatile (".option push\n"
                  ".option arch, +zifencei\n"
                  "fence.i\n"
                  ".option pop" ::: "memory");
    return 0;

unmap:
    exit_mmap(mm);
    put_pgdir(mm);
destroy_mm:
    mm_destroy(mm);
    return ret;
}

//回收旧地址空间、建立新地址空间，并让当前进程的映像变成新的程序。
//清理旧的mm，调用 1oad_icode装入ELF程序，并更新进程名称和执行上下文
int do_execve(const char *name, size_t len, unsigned char *binary, size_t size)
{
    struct mm_struct *old_mm = current->mm;
    char local_name[PROC_NAME_LEN + 1] = {0};
    if (len > PROC_NAME_LEN)
    {
        len = PROC_NAME_LEN;
    }
    if (len != 0 && !copy_from_user(old_mm, local_name, name, len, 0))
    {
        return -E_INVAL;
    }
    if (size < sizeof(struct elfhdr))
    {
        return -E_INVAL_ELF;
    }
    if (!user_mem_check(old_mm, (uintptr_t)binary, size, 0))
    {
        return -E_INVAL;
    }

    struct Page *image = NULL;
    size_t image_pages = 0;
    if (old_mm != NULL)
    {
        // The source belongs to the old address space. Keep it alive across exec.
        image_pages = ROUNDUP(size, PGSIZE) / PGSIZE;
        image = alloc_pages(image_pages);
        if (image == NULL)
        {
            return -E_NO_MEM;
        }
        if (!copy_from_user(old_mm, page2kva(image), binary, size, 0))
        {
            free_pages(image, image_pages);
            return -E_INVAL;
        }
        binary = page2kva(image);

        current->mm = NULL;
        current->pgdir = boot_pgdir_pa;
        lsatp(boot_pgdir_pa);
        flush_tlb();
        if (mm_count_dec(old_mm) == 0)
        {
            exit_mmap(old_mm);
            put_pgdir(old_mm);
            mm_destroy(old_mm);
        }
    }

    int ret = load_icode(binary, size);
    if (image != NULL)
    {
        free_pages(image, image_pages);
    }
    if (ret == 0)
    {
        set_proc_name(current, local_name);
    }
    else if (old_mm != NULL)
    {
        // The old user image is already gone, so it cannot resume.
        do_exit(ret);
    }
    return ret;
}

int do_wait(int pid, int *code_store)
{
    if (pid < 0 || pid >= MAX_PID)
    {
        return -E_BAD_PROC;
    }
    struct mm_struct *mm = current->mm;
    if (code_store != NULL && !user_mem_check(mm, (uintptr_t)code_store, sizeof(int), 1))
    {
        return -E_INVAL;
    }

    for (;;)
    {
        bool intr_flag;
        local_intr_save(intr_flag);
        struct proc_struct *child = pid == 0 ? current->cptr : find_proc(pid);
        if (child == NULL || child->parent != current)
        {
            local_intr_restore(intr_flag);
            return -E_BAD_PROC;
        }
        for (; child != NULL && child->state != PROC_ZOMBIE;
             child = pid == 0 ? child->optr : NULL)
        {
        }
        if (child != NULL)
        {
            if (code_store != NULL &&
                !copy_to_user(mm, code_store, &child->exit_code, sizeof(int)))
            {
                local_intr_restore(intr_flag);
                return -E_INVAL;
            }
            unhash_proc(child);
            remove_links(child);
            local_intr_restore(intr_flag);
            put_kstack(child);
            kfree(child);
            return 0;
        }

        current->wait_state = WT_CHILD;
        current->state = PROC_SLEEPING;
        schedule();
        local_intr_restore(intr_flag);
        if (current->flags & PF_EXITING)
        {
            return do_exit(-E_KILLED);
        }
    }
}

static int kernel_execve(const char *name, unsigned char *binary, size_t size)
{
    assert(current->mm == NULL);
    // The initial kernel-thread frame already occupies the reserved stack top.
    current->tf = (struct trapframe *)(current->kstack + KSTACKSIZE) - 1;//tf指向栈顶
    int ret = do_execve(name, strlen(name), binary, size);//准备好程序和参数，调用do_execve加载程序
    if (ret != 0)
    {
        return ret;
    }
    intr_disable();
    forkrets(current->tf);
    panic("forkrets returned");
}


//lab5 function3 2412979
int
do_fork(uint32_t clone_flags, uintptr_t stack, struct trapframe *tf)
{
    if (nr_process >= MAX_PROCESS)
    {
        return -E_NO_FREE_PROC;
    }

    struct proc_struct *proc = alloc_proc();
    if (proc == NULL)
    {
        return -E_NO_MEM;
    }
    proc->parent = current;
    set_proc_name(proc, current->name);

    int ret = setup_kstack(proc);
    if (ret != 0)
    {
        goto free_proc;
    }
    ret = copy_mm(clone_flags, proc);
    if (ret != 0)
    {
        goto free_stack;
    }
    copy_thread(proc, stack, tf);

    bool intr_flag;
    local_intr_save(intr_flag);
    int pid = proc->pid = get_pid();
    hash_proc(proc);
    set_links(proc);
    wakeup_proc(proc);
    local_intr_restore(intr_flag);
    return pid;

free_stack:
    put_kstack(proc);
free_proc:
    kfree(proc);
    return ret;
}


//lab5 function4 2412979
int
do_exit(int error_code)
{
    if (current == idleproc || current == initproc)
    {
        panic("idle or init process cannot exit");
    }

    struct mm_struct *mm = current->mm;
    if (mm != NULL)
    {
        // Switch away from the user page table before releasing it.
        lsatp(boot_pgdir_pa);
        flush_tlb();
        current->pgdir = boot_pgdir_pa;
        current->mm = NULL;
        if (mm_count_dec(mm) == 0)
        {
            exit_mmap(mm);
            put_pgdir(mm);
            mm_destroy(mm);
        }
    }

    bool intr_flag;
    local_intr_save(intr_flag);
    current->exit_code = error_code;
    current->state = PROC_ZOMBIE;
    if (current->parent->wait_state == WT_CHILD)
    {
        wakeup_proc(current->parent);
    }

    while (current->cptr != NULL)
    {
        struct proc_struct *child = current->cptr;
        current->cptr = child->optr;
        if (current->cptr != NULL)
        {
            current->cptr->yptr = NULL;
        }

        child->parent = initproc;
        child->yptr = NULL;
        child->optr = initproc->cptr;
        if (child->optr != NULL)
        {
            child->optr->yptr = child;
        }
        initproc->cptr = child;
        if (child->state == PROC_ZOMBIE && initproc->wait_state == WT_CHILD)
        {
            wakeup_proc(initproc);
        }
    }
    local_intr_restore(intr_flag);

    // The parent reclaims the kernel stack once this process stops running.
    schedule();
    panic("do_exit returned");
}

int
do_yield(void)
{
    current->need_resched = 1;
    return 0;
}

int
do_kill(int pid)
{
    bool intr_flag;
    local_intr_save(intr_flag);
    struct proc_struct *proc = find_proc(pid);
    int ret = -E_INVAL;
    if (proc != NULL && proc != initproc)
    {
        ret = -E_KILLED;
        if (proc->state != PROC_ZOMBIE && !(proc->flags & PF_EXITING))
        {
            proc->flags |= PF_EXITING;
            if (proc->state == PROC_SLEEPING && (proc->wait_state & WT_INTERRUPTED))
            {
                wakeup_proc(proc);
            }
            ret = 0;
        }
    }
    local_intr_restore(intr_flag);
    return ret;
}


#define __KERNEL_EXECVE(name, binary, size) ({           \
    cprintf("kernel_execve: pid = %d, name = \"%s\".\n", \
            current->pid, name);                         \
    kernel_execve(name, binary, (size_t)(size));         \
})

#define KERNEL_EXECVE(x) ({                                    \
    extern unsigned char _binary_obj___user_##x##_out_start[], \
        _binary_obj___user_##x##_out_size[];                   \
    __KERNEL_EXECVE(#x, _binary_obj___user_##x##_out_start,    \
                    _binary_obj___user_##x##_out_size);        \
})

#define __KERNEL_EXECVE2(x, xstart, xsize) ({   \
    extern unsigned char xstart[], xsize[];     \
    __KERNEL_EXECVE(#x, xstart, (size_t)xsize); \
})

#define KERNEL_EXECVE2(x, xstart, xsize) __KERNEL_EXECVE2(x, xstart, xsize)


//lab5 function2 2411356
static int user_main(void *arg)
{
#ifdef TEST
    return KERNEL_EXECVE2(TEST, TESTSTART, TESTSIZE);
#else
    return KERNEL_EXECVE(priority);
#endif
}

static int init_main(void *arg)
{
    size_t free_pages = nr_free_pages();
    size_t allocated = kallocated();
    check_sync();
    int pid = kernel_thread(user_main, NULL, 0);
    if (pid <= 0)
    {
        panic("create user_main failed: %e", pid);
    }
    struct proc_struct *user = find_proc(pid);
    assert(user != NULL && user->parent == current);
    set_proc_name(user, "user_main");

    while (do_wait(0, NULL) == 0)
    {
        schedule();
    }
    cprintf("all user-mode processes have quit.\n");
    assert(initproc->cptr == NULL && initproc->optr == NULL && initproc->yptr == NULL);
    assert(nr_process == 2 && list_next(&proc_list) == &initproc->list_link &&
           list_next(&initproc->list_link) == &proc_list);
    assert(nr_free_pages() == free_pages);
    assert(kallocated() == allocated);
    cprintf("init check memory pass.\n");
#ifdef DEBUG_GRADE
    sbi_shutdown();
#endif

    for (;;)
    {
        current->state = PROC_SLEEPING;
        schedule();
    }
}

// proc_init - initialize idleproc and create initproc
void
proc_init(void)
{
    list_init(&proc_list);
    for (int i = 0; i < HASH_LIST_SIZE; i++)
    {
        list_init(hash_list + i);
    }

    if ((idleproc = alloc_proc()) == NULL)
    {
        panic("cannot alloc idleproc.\n");
    }
    idleproc->pid = 0;
    idleproc->state = PROC_RUNNABLE;
    idleproc->kstack = (uintptr_t)bootstack;
    idleproc->need_resched = 1;
    set_proc_name(idleproc, "idle");
    nr_process++;
    current = idleproc;

    int pid = kernel_thread(init_main, NULL, 0);//传的是init_main函数的地址，init_main函数是内核线程的入口函数
    if (pid <= 0)
    {
        panic("create init_main failed.\n");
    }
    initproc = find_proc(pid);
    assert(initproc != NULL);
    set_proc_name(initproc, "init");

    assert(idleproc != NULL && idleproc->pid == 0);
    assert(initproc != NULL && initproc->pid == 1);
}


void
cpu_idle(void)
{
    while (1)
    {
        if (current->need_resched)
        {
            schedule();
        }
    }
}

void
proc_run(struct proc_struct *proc)
{
    if (proc == current)
    {
        return;
    }

    bool intr_flag;
    local_intr_save(intr_flag);

    struct proc_struct *prev = current;
    current = proc;
    lsatp(proc->pgdir);
    flush_tlb();
    switch_to(&prev->context, &proc->context);

    local_intr_restore(intr_flag);
}

// For lab6, set the process's priority (bigger value will get more CPU time)
void lab6_set_priority(uint32_t priority)
{
    cprintf("set priority to %d\n", priority);
    if (priority == 0)
        current->lab6_priority = 1;
    else
        current->lab6_priority = priority;
}

// do_sleep - set current process state to sleep and add timer with "time"
//          - then call scheduler. if process run again, delete timer first.
int do_sleep(unsigned int time)
{
    if (time == 0)
    {
        return 0;
    }
    bool intr_flag;
    local_intr_save(intr_flag);
    timer_t __timer, *timer = timer_init(&__timer, current, time);
    current->state = PROC_SLEEPING;
    current->wait_state = WT_TIMER;
    add_timer(timer);
    local_intr_restore(intr_flag);

    schedule();

    del_timer(timer);
    return 0;
}
