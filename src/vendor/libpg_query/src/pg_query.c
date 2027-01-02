#if defined(__linux__) && !defined(_GNU_SOURCE)
/* Allow using pthread_getattr_np on glibc/musl. Must precede any includes. */
#define _GNU_SOURCE
#endif

#include "pg_query.h"
#include "pg_query_internal.h"

#include <miscadmin.h>
#include <mb/pg_wchar.h>
#include <utils/memutils.h>
#include <utils/memdebug.h>
#include <utils/guc_hooks.h>

#ifdef HAVE_PTHREAD
#include <pthread.h>
#endif

#if defined(HAVE_PTHREAD) && (defined(__FreeBSD__) || defined(__NetBSD__))
/* For pthread_attr_get_np() */
#include <pthread_np.h>
#endif

#if defined(_WIN32)
/* For GetCurrentThreadStackLimits(); port/win32.h already sets _WIN32_WINNT. */
#include <windows.h>
#endif

#include <signal.h>

const char* progname = "pg_query";

__thread sig_atomic_t pg_query_initialized = 0;

#ifdef HAVE_PTHREAD
static pthread_key_t pg_query_thread_exit_key;
static void pg_query_thread_exit(void *key);
#endif

static __thread char *pg_query_lowest_stackaddr = NULL;
static char *get_lowest_stackaddr(void);
static void set_max_stack_depth(void);
static void pg_query_enter_stack_depth_check(void);
static void pg_query_exit_stack_depth_check(void);

void pg_query_init(void)
{
	if (pg_query_initialized != 0) return;

	MemoryContextInit();
	SetDatabaseEncoding(PG_UTF8);

#ifdef HAVE_PTHREAD
	pthread_key_create(&pg_query_thread_exit_key, pg_query_thread_exit);
	pthread_setspecific(pg_query_thread_exit_key, TopMemoryContext);
#endif
	pg_query_initialized = 1;	/* zusql: once it has worked */
}

void pg_query_free_top_memory_context(MemoryContext context)
{
	Assert(MemoryContextIsValid(context));

	/*
	 * After this, no memory contexts are valid anymore, so ensure that
	 * the current context is the top-level context.
	 */
	Assert(TopMemoryContext == CurrentMemoryContext);

	MemoryContextDeleteChildren(context);

	context->methods->delete_context(context);

	VALGRIND_DESTROY_MEMPOOL(context);

	/*
	 * zusql: delete_context() keeps a default-sized context, as this one is,
	 * on aset.c's freelist instead of freeing it. Emptying the freelist now
	 * frees it; the free() that was here left it on the freelist, freed, for
	 * the next pg_query_init() in this thread to reuse.
	 */
	AllocSetDeleteFreeList();

	/* Reset pointers */
	TopMemoryContext = NULL;
	CurrentMemoryContext = NULL;
	ErrorContext = NULL;
	pg_query_initialized = 0;	/* zusql: the next parse initialises again */
}

#ifdef HAVE_PTHREAD
static void pg_query_thread_exit(void *key)
{
	MemoryContext context = (MemoryContext) key;
	pg_query_free_top_memory_context(context);
}
#endif

void pg_query_exit(void)
{
	if (TopMemoryContext == NULL)
		return;					/* zusql: nothing parsed in this thread */
#ifdef HAVE_PTHREAD
	/* zusql: freed now, so not again when the thread exits */
	pthread_setspecific(pg_query_thread_exit_key, NULL);
#endif
	pg_query_free_top_memory_context(TopMemoryContext);
}

/*
 * zusql: NULL when memory runs out, instead of an error that no PG_TRY
 * catches; every caller returns pg_query_make_error("out of memory") then.
 * A first initialisation that fails is undone, so the next call tries again.
 */
MemoryContext pg_query_enter_memory_context(void)
{
	MemoryContext volatile ctx = NULL;

	PG_TRY();
	{
		pg_query_init();
		pg_query_enter_stack_depth_check();

		Assert(CurrentMemoryContext == TopMemoryContext);
		ctx = AllocSetContextCreate(TopMemoryContext,
									"pg_query",
									ALLOCSET_DEFAULT_SIZES);
		MemoryContextSwitchTo(ctx);
	}
	PG_CATCH();
	{
		if (ErrorContext != NULL)
		{
			FlushErrorState();
			MemoryContextSwitchTo(TopMemoryContext);
		}
		else if (TopMemoryContext != NULL)
		{
			/* MemoryContextInit() failed half way: elog.c jumped here with
			 * no error data, as it does before ErrorContext exists */
			pg_query_free_top_memory_context(TopMemoryContext);
		}
		pg_query_exit_stack_depth_check();
		ctx = NULL;
	}
	PG_END_TRY();

	return ctx;
}

void pg_query_exit_memory_context(MemoryContext ctx)
{
	// Return to previous PostgreSQL memory context
	MemoryContextSwitchTo(TopMemoryContext);

	MemoryContextDelete(ctx);
	ctx = NULL;

	pg_query_exit_stack_depth_check();
}

/*
 * zusql: what pg_query_make_error() returns when it cannot allocate; static,
 * so that pg_query_free_error() leaves it alone.
 */
static PgQueryError pg_query_out_of_memory_error = {
	.message = (char *) "out of memory",
	.funcname = (char *) "",
	.filename = (char *) "",
};

/*
 * zusql: an error that did not come from a Postgres error report, with every
 * field set, as upstream's open pull request #410 has it; and when that
 * cannot be allocated, a static "out of memory" error.
 */
PgQueryError *pg_query_make_error(const char *message)
{
	PgQueryError *error = calloc(1, sizeof(PgQueryError));

	if (error == NULL)
		return &pg_query_out_of_memory_error;
	error->message = strdup(message);
	error->funcname = strdup("");
	error->filename = strdup("");
	if (error->message == NULL || error->funcname == NULL || error->filename == NULL)
	{
		pg_query_free_error(error);
		return &pg_query_out_of_memory_error;
	}
	return error;
}

/*
 * zusql: the error a PG_CATCH block is handling, copied out of the memory
 * context and flushed. What the catch blocks did inline, with each
 * allocation checked: when copying runs out of memory, which is likely when
 * the error is itself "out of memory", the result is
 * pg_query_make_error("out of memory"). Never raises.
 */
PgQueryError *pg_query_make_error_from_catch(MemoryContext context)
{
	PgQueryError *volatile error = NULL;

	PG_TRY();
	{
		ErrorData  *error_data;

		MemoryContextSwitchTo(context);
		error_data = CopyErrorData();

		// Note: This is intentionally malloc so exiting the memory context doesn't free this
		error = calloc(1, sizeof(PgQueryError));
		if (error != NULL)
		{
			error->message = strdup(error_data->message);
			error->filename = strdup(error_data->filename);
			error->funcname = strdup(error_data->funcname);
			error->lineno = error_data->lineno;
			error->cursorpos = error_data->cursorpos;
			if (error->message == NULL || error->filename == NULL || error->funcname == NULL)
			{
				pg_query_free_error(error);
				error = NULL;
			}
		}
	}
	PG_CATCH();
	{
		/* CopyErrorData() ran out of memory; nothing was malloc'd */
	}
	PG_END_TRY();

	MemoryContextSwitchTo(context);
	FlushErrorState();
	return error != NULL ? error : pg_query_make_error("out of memory");
}

void pg_query_free_error(PgQueryError *error)
{
	if (error == &pg_query_out_of_memory_error)
		return;					/* zusql: static */
	free(error->message);
	free(error->funcname);
	free(error->filename);

	if (error->context) {
		free(error->context);
	}

	free(error);
}

/*
 * Get this thread's lowest addressable stack address and cache it for
 * subsequent calls. Returns NULL if address can't be determined.
 */
static char *get_lowest_stackaddr(void)
{
	if (pg_query_lowest_stackaddr)
		return pg_query_lowest_stackaddr;

#if defined(_WIN32)
	{
		ULONG_PTR	low, high;

		GetCurrentThreadStackLimits(&low, &high);

		if (low == 0)
			return NULL;

		pg_query_lowest_stackaddr = (char *) low;
	}
#elif defined(HAVE_PTHREAD) && defined(__linux__)
	{
		pthread_attr_t attr;
		void	   *stack_addr = NULL;
		size_t		stack_size = 0;

		if (pthread_getattr_np(pthread_self(), &attr) != 0)
			return NULL;

		if (pthread_attr_getstack(&attr, &stack_addr, &stack_size) == 0 && stack_addr != NULL)
			pg_query_lowest_stackaddr = (char *) stack_addr;

		pthread_attr_destroy(&attr);
	}
#elif defined(HAVE_PTHREAD) && defined(__APPLE__)
	{
		char	   *stack_high = (char *) pthread_get_stackaddr_np(pthread_self());
		size_t		stack_size = pthread_get_stacksize_np(pthread_self());

		if (stack_size == 0)
			return NULL;

		pg_query_lowest_stackaddr = stack_high - stack_size;
	}
#elif defined(HAVE_PTHREAD) && (defined(__FreeBSD__) || defined(__NetBSD__))
	{
		pthread_attr_t attr;
		void	   *stack_addr = NULL;
		size_t		stack_size = 0;

		if (pthread_attr_init(&attr) != 0)
			return NULL;

		if (pthread_attr_get_np(pthread_self(), &attr) == 0 &&
			pthread_attr_getstack(&attr, &stack_addr, &stack_size) == 0 &&
			stack_addr != NULL)
		{
			pg_query_lowest_stackaddr = (char *) stack_addr;
		}

		pthread_attr_destroy(&attr);
	}
#endif

	return pg_query_lowest_stackaddr;
}

/*
 * Raise max_stack_depth to fit the headroom on the calling thread's stack,
 * capped at 2MB, similar to how InitializeGUCOptionsFromEnvironment sets
 * max_stack_depth.
 *
 * Re-evaluated for each call, since libpg_query gets embedded into other
 * programs, so we have to be conscious of our place in the stack, and measure
 * the remaining stack space we can use below the current address.
 */
static void set_max_stack_depth(void)
{
	char		stack_here;
	char*		lowest_stackaddr = get_lowest_stackaddr();
	ssize_t		usable_stack_depth;
	ssize_t		new_limit;

	if (lowest_stackaddr == NULL)
		return;

	usable_stack_depth = (ssize_t) (&stack_here - lowest_stackaddr);
	if (usable_stack_depth < 0)
		return;

	/*
	 * Determine new limit keeping a similar padding to Postgres via
	 * STACK_DEPTH_SLOP (512 kB) to account for error handling and places
	 * where we don't check stack depth frequently.
	 */
	new_limit = (usable_stack_depth - STACK_DEPTH_SLOP) / 1024;

	/*
	 * In case the new limit would put us below 100 kB, ignore it, since that
	 * is our required minimum and the default of the setting.
	 */
	if (new_limit <= 100)
		return;

	/* Clamp at 2MB, like Postgres auto-detection logic. */
	if (new_limit > 2048)
		new_limit = 2048;

	max_stack_depth = (int) new_limit;
	assign_max_stack_depth((int) new_limit, NULL);
}

/*
 * Stack depth checking is set up per libpg_query call, since we get called
 * from varying stack depths in the host program: the reference point is where
 * the call starts, and the budget is sized to the stack left below it.
 *
 * Recursive code (e.g. the tree walkers) measures the current stack depth
 * against this and raises a "stack depth limit exceeded" error before we
 * overflow and crash, like Postgres does.
 */
static void pg_query_enter_stack_depth_check(void)
{
	/* Set the reference point, similar to how Postgres does in its main() */
	set_stack_base();

	/* Must follow set_stack_base() so both measure from the same point */
	set_max_stack_depth();
}

/*
 * The reference point is only valid for the call it was measured in. Clear it
 * on exit, so a stack depth check that runs outside of a libpg_query call is a
 * no-op, instead of comparing against a stale base from a different frame.
 */
static void pg_query_exit_stack_depth_check(void)
{
	restore_stack_base(NULL);
}
