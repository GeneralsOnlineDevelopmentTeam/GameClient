/*
**	Command & Conquer Generals(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#if defined(RTS_DEBUG) || defined(IG_DEBUG_STACKTRACE)

#pragma pack(push, 8)

#include "Common/StackDump.h"
#include "Common/Debug.h"

#include "DbgHelpLoader.h"

// GenOnline @bugfix arcticdolphin 12/12/2026 RtlCaptureContext reads the frame of its caller through ebp on x86, so each
// function that calls it keeps its frame pointer and is NOINLINE because an inlined copy loses this setting.
#if defined(_MSC_VER) && defined(_M_IX86)
#pragma optimize("y", off)
#endif

// GenOnline @bugfix arcticdolphin 12/12/2026 On x86 RtlCaptureContext returns the context one frame above the function that
// calls it, so the walk already leaves out one frame.
#if defined(_M_IX86) || defined(__i386__)
static const unsigned int CAPTURED_CONTEXT_SKIPPED_FRAMES = 1;
#else
static const unsigned int CAPTURED_CONTEXT_SKIPPED_FRAMES = 0;
#endif

//*****************************************************************************
//	Prototypes
//*****************************************************************************
BOOL InitSymbolInfo();
void MakeStackTrace(CONTEXT& context, int skipFrames, void (*callback)(const char*));
void GetFunctionDetails(void *pointer, char*name, char*filename, unsigned int* linenumber, unsigned int* address);
void WriteStackLine(void*address, void (*callback)(const char*));

// GenOnline @feature bobtista 11/06/2026 Walk the stack with the 64-bit DbgHelp API
// (StackWalk64 + STACKFRAME64) instead of the legacy 32-bit STACKFRAME so addresses are not
// truncated on the x64 build. The image machine type selects the unwinder; on x86 this is
// fully equivalent to the old IMAGE_FILE_MACHINE_I386 walk.
static DWORD getStackWalkMachineType()
{
#if defined(_M_X64) || defined(__x86_64__)
	return IMAGE_FILE_MACHINE_AMD64;
#elif defined(_M_IX86) || defined(__i386__)
	return IMAGE_FILE_MACHINE_I386;
#else
	#error "Unsupported architecture for stack walking"
#endif
}

// Seed a STACKFRAME64 with the program counter, stack and frame pointers from a captured CONTEXT.
static void initStackFrame64(STACKFRAME64& frame, const CONTEXT& context)
{
	memset(&frame, 0, sizeof(frame));
	frame.AddrPC.Mode = AddrModeFlat;
	frame.AddrStack.Mode = AddrModeFlat;
	frame.AddrFrame.Mode = AddrModeFlat;
#if defined(_M_X64) || defined(__x86_64__)
	frame.AddrPC.Offset = context.Rip;
	frame.AddrStack.Offset = context.Rsp;
	frame.AddrFrame.Offset = context.Rbp;
#elif defined(_M_IX86) || defined(__i386__)
	frame.AddrPC.Offset = context.Eip;
	frame.AddrStack.Offset = context.Esp;
	frame.AddrFrame.Offset = context.Ebp;
#else
	#error "Unsupported architecture for stack walking"
#endif
}


//*****************************************************************************
//*****************************************************************************
void StackDumpDefaultHandler(const char*line)
{
	DEBUG_LOG(("%s", line));
}


//*****************************************************************************
//*****************************************************************************
NOINLINE void StackDump(void (*callback)(const char*))
{
	if (callback == nullptr)
	{
		callback = StackDumpDefaultHandler;
	}

	if (!InitSymbolInfo())
		return;

	CONTEXT context;
	RtlCaptureContext(&context);

	MakeStackTrace(context, 2 - CAPTURED_CONTEXT_SKIPPED_FRAMES, callback);
}


//*****************************************************************************
//*****************************************************************************
void StackDumpFromContext(DWORD eip,DWORD esp,DWORD ebp, void (*callback)(const char*))
{
	if (callback == nullptr)
	{
		callback = StackDumpDefaultHandler;
	}

	if (!InitSymbolInfo())
		return;

	CONTEXT context;
	memset(&context, 0, sizeof(context));
	context.ContextFlags = CONTEXT_FULL;
#if defined(_M_X64) || defined(__x86_64__)
	context.Rip = eip;
	context.Rsp = esp;
	context.Rbp = ebp;
#elif defined(_M_IX86) || defined(__i386__)
	context.Eip = eip;
	context.Esp = esp;
	context.Ebp = ebp;
#endif

	MakeStackTrace(context, 0, callback);
}


//*****************************************************************************
//*****************************************************************************
BOOL InitSymbolInfo()
{
	if (DbgHelpLoader::isLoaded())
		return TRUE;

	if (DbgHelpLoader::isFailed())
		return FALSE;

	if (!DbgHelpLoader::load())
	{
		atexit(DbgHelpLoader::unload);
		return FALSE;
	}

	char pathname[_MAX_PATH+1];
	char drive[10];
	char directory[_MAX_PATH+1];
	HANDLE process;

	DbgHelp::SymSetOptions(SYMOPT_DEFERRED_LOADS | SYMOPT_UNDNAME | SYMOPT_LOAD_LINES | SYMOPT_OMAP_FIND_NEAREST);

	process = GetCurrentProcess();

	//Get the apps name
	::GetModuleFileName(nullptr, pathname, _MAX_PATH);

	// turn it into a search path
	_splitpath(pathname, drive, directory, nullptr, nullptr);
	sprintf(pathname, "%s:\\%s", drive, directory);

	// append the current directory to build a search path for SymInit
	::lstrcat(pathname, ";.;");

	if(DbgHelp::SymInitialize(process, pathname, FALSE))
	{
		// regenerate the name of the app
		::GetModuleFileName(nullptr, pathname, _MAX_PATH);
		if(DbgHelp::SymLoadModule64(process, nullptr, pathname, nullptr, 0, 0))
		{
				//Load any other relevant modules (ie dlls) here
				atexit(DbgHelpLoader::unload);
				return TRUE;
		}
	}

	DbgHelpLoader::unload();
	return FALSE;
}


//*****************************************************************************
//*****************************************************************************
void MakeStackTrace(CONTEXT& context, int skipFrames, void (*callback)(const char*))
{
STACKFRAME64    stack_frame;
BOOL            b_ret = TRUE;

HANDLE thread = GetCurrentThread();
HANDLE process = GetCurrentProcess();

const DWORD machineType = getStackWalkMachineType();
initStackFrame64(stack_frame, context);

{
		callback("Call Stack\n**********\n");

		// Skip some ?
		unsigned int skip = skipFrames;
		while (b_ret&&skip)
		{
				b_ret = DbgHelp::StackWalk64(    machineType,
										process,
										thread,
										&stack_frame,
										&context,
										nullptr,
										DbgHelp::SymFunctionTableAccess64,
										DbgHelp::SymGetModuleBase64,
										nullptr);
				skip--;
		}

		skip = 30;
		while(b_ret&&skip)
		{

				b_ret = DbgHelp::StackWalk64(    machineType,
										process,
										thread,
										&stack_frame,
										&context,
										nullptr,
										DbgHelp::SymFunctionTableAccess64,
										DbgHelp::SymGetModuleBase64,
										nullptr);



				if (b_ret) WriteStackLine((void *)(ULONG_PTR) stack_frame.AddrPC.Offset, callback);
				skip--;
		}
}
}


//*****************************************************************************
//*****************************************************************************
void GetFunctionDetails(void *pointer, char*name, char*filename, unsigned int* linenumber, unsigned int* address)
{
	if (!InitSymbolInfo())
		return;

	if (name)
	{
		strcpy(name, "<Unknown>");
	}
	if (filename)
	{
		strcpy(filename, "<Unknown>");
	}
	if (linenumber)
	{
		*linenumber = 0xFFFFFFFF;
	}
	if (address)
	{
		*address = 0xFFFFFFFF;
	}

	DWORD64 symDisplacement = 0;
	DWORD lineDisplacement = 0;

    HANDLE process = ::GetCurrentProcess();

    char symbol_buffer[512 + sizeof(IMAGEHLP_SYMBOL64)];
    memset(symbol_buffer, 0, sizeof(symbol_buffer));

    PIMAGEHLP_SYMBOL64 psymbol = (PIMAGEHLP_SYMBOL64)symbol_buffer;
    psymbol->SizeOfStruct = sizeof(symbol_buffer);
    psymbol->MaxNameLength = 512;

	if (DbgHelp::SymGetSymFromAddr64(process, (DWORD64)(ULONG_PTR) pointer, &symDisplacement, psymbol))
	{
		if (name)
		{
			strcpy(name, psymbol->Name);
			strcat(name, "();");
		}

		// Get line now

		IMAGEHLP_LINE64 line;
		memset(&line,0,sizeof(line));
		line.SizeOfStruct = sizeof(line);

		if (DbgHelp::SymGetLineFromAddr64(process, (DWORD64)(ULONG_PTR) pointer, &lineDisplacement, &line))
		{
			if (filename)
			{
				strcpy(filename, line.FileName);
			}
			if (linenumber)
			{
				*linenumber = (unsigned int)line.LineNumber;
			}
			if (address)
			{
				*address = (unsigned int)line.Address;
			}
		}
	}
}


//*****************************************************************************
// Gets last x addresses from the stack
//*****************************************************************************
NOINLINE void FillStackAddresses(void**addresses, unsigned int count, unsigned int skip)
{
	if (!InitSymbolInfo())
		return;

	STACKFRAME64	stack_frame;


	HANDLE thread = GetCurrentThread();
	HANDLE process = GetCurrentProcess();

	CONTEXT context;
	RtlCaptureContext(&context);

	const DWORD machineType = getStackWalkMachineType();
	initStackFrame64(stack_frame, context);

	if (skip >= CAPTURED_CONTEXT_SKIPPED_FRAMES)
		skip -= CAPTURED_CONTEXT_SKIPPED_FRAMES;

{
		Bool stillgoing = TRUE;
//	unsigned int cd = count;

		// Skip some?
		while (stillgoing&&skip)
		{
			stillgoing = DbgHelp::StackWalk64(machineType,
								process,
								thread,
								&stack_frame,
								&context,
								nullptr,
								DbgHelp::SymFunctionTableAccess64,
								DbgHelp::SymGetModuleBase64,
								nullptr) != 0;
			skip--;
		}

		while(stillgoing&&count)
		{
			stillgoing = DbgHelp::StackWalk64(machineType,
								process,
								thread,
								&stack_frame,
								&context,
								nullptr,
								DbgHelp::SymFunctionTableAccess64,
								DbgHelp::SymGetModuleBase64,
								nullptr) != 0;
			if (stillgoing)
			{
				*addresses  = (void*)(ULONG_PTR)stack_frame.AddrPC.Offset;
				addresses++;
				count--;
			}
		}

		// Fill remainder
		while (count)
		{
			*addresses = nullptr;
			addresses++;
			count--;
		}

	}
/*
	else
	{
		memset(addresses,nullptr,count*sizeof(void*));
	}
*/
}



//*****************************************************************************
// Do full stack dump using an address array
//*****************************************************************************
void StackDumpFromAddresses(void**addresses, unsigned int count, void (*callback)(const char *))
{
	if (callback == nullptr)
	{
		callback = StackDumpDefaultHandler;
	}

	if (!InitSymbolInfo())
		return;

	while ((count--) && (*addresses!=nullptr))
	{
		WriteStackLine(*addresses,callback);
		addresses++;
	}
}


AsciiString g_LastErrorDump;
//*****************************************************************************
//*****************************************************************************
void WriteStackLine(void*address, void (*callback)(const char*))
{
	static char line[MAX_PATH];
	static char function_name[512];
	static char filename[MAX_PATH];
	unsigned int linenumber;
	unsigned int addr;

	GetFunctionDetails(address, function_name, filename, &linenumber, &addr);
    sprintf(line, "  %s(%d) : %s 0x%08p", filename, linenumber, function_name, address);
		if (g_LastErrorDump.isNotEmpty()) {
			g_LastErrorDump.concat(line);
			g_LastErrorDump.concat("\n");
		}
	callback(line);
#if defined(GENONLINE)
	callback("\n");
#endif
}


#if defined(_M_X64) || defined(__x86_64__)
// GenOnline @fix bobtista 23/12/2026 A 64 bit exception context walks as it is, because the DWORD registers of StackDumpFromContext cut addresses above 4 GiB.
static void StackDumpFromExceptionContext(const CONTEXT* exceptionContext)
{
	if (!InitSymbolInfo())
		return;

	CONTEXT context = *exceptionContext;
	MakeStackTrace(context, 0, StackDumpDefaultHandler);
}
#endif

//*****************************************************************************
//*****************************************************************************
void DumpExceptionInfo( unsigned int u, EXCEPTION_POINTERS* e_info )
{
	DEBUG_LOG_RAW(("\n"));
	DEBUG_LOG(( "********** EXCEPTION DUMP ****************" ));
	/*
	** List of possible exceptions
	*/
	 g_LastErrorDump.clear();

	static const unsigned int _codes[] = {
		EXCEPTION_ACCESS_VIOLATION,
		EXCEPTION_ARRAY_BOUNDS_EXCEEDED,
		EXCEPTION_BREAKPOINT,
		EXCEPTION_DATATYPE_MISALIGNMENT,
		EXCEPTION_FLT_DENORMAL_OPERAND,
		EXCEPTION_FLT_DIVIDE_BY_ZERO,
		EXCEPTION_FLT_INEXACT_RESULT,
		EXCEPTION_FLT_INVALID_OPERATION,
		EXCEPTION_FLT_OVERFLOW,
		EXCEPTION_FLT_STACK_CHECK,
		EXCEPTION_FLT_UNDERFLOW,
		EXCEPTION_ILLEGAL_INSTRUCTION,
		EXCEPTION_IN_PAGE_ERROR,
		EXCEPTION_INT_DIVIDE_BY_ZERO,
		EXCEPTION_INT_OVERFLOW,
		EXCEPTION_INVALID_DISPOSITION,
		EXCEPTION_NONCONTINUABLE_EXCEPTION,
		EXCEPTION_PRIV_INSTRUCTION,
		EXCEPTION_SINGLE_STEP,
		EXCEPTION_STACK_OVERFLOW,
		0xffffffff
	};

	/*
	** Information about each exception type.
	*/
	static char const * _code_txt[] = {
		"Error code: EXCEPTION_ACCESS_VIOLATION\nDescription: The thread tried to read from or write to a virtual address for which it does not have the appropriate access.",
		"Error code: EXCEPTION_ARRAY_BOUNDS_EXCEEDED\nDescription: The thread tried to access an array element that is out of bounds and the underlying hardware supports bounds checking.",
		"Error code: EXCEPTION_BREAKPOINT\nDescription: A breakpoint was encountered.",
		"Error code: EXCEPTION_DATATYPE_MISALIGNMENT\nDescription: The thread tried to read or write data that is misaligned on hardware that does not provide alignment. For example, 16-bit values must be aligned on 2-byte boundaries; 32-bit values on 4-byte boundaries, and so on.",
		"Error code: EXCEPTION_FLT_DENORMAL_OPERAND\nDescription: One of the operands in a floating-point operation is denormal. A denormal value is one that is too small to represent as a standard floating-point value.",
		"Error code: EXCEPTION_FLT_DIVIDE_BY_ZERO\nDescription: The thread tried to divide a floating-point value by a floating-point divisor of zero.",
		"Error code: EXCEPTION_FLT_INEXACT_RESULT\nDescription: The result of a floating-point operation cannot be represented exactly as a decimal fraction.",
		"Error code: EXCEPTION_FLT_INVALID_OPERATION\nDescription: Some strange unknown floating point operation was attempted.",
		"Error code: EXCEPTION_FLT_OVERFLOW\nDescription: The exponent of a floating-point operation is greater than the magnitude allowed by the corresponding type.",
		"Error code: EXCEPTION_FLT_STACK_CHECK\nDescription: The stack overflowed or underflowed as the result of a floating-point operation.",
		"Error code: EXCEPTION_FLT_UNDERFLOW\nDescription:	The exponent of a floating-point operation is less than the magnitude allowed by the corresponding type.",
		"Error code: EXCEPTION_ILLEGAL_INSTRUCTION\nDescription:	The thread tried to execute an invalid instruction.",
		"Error code: EXCEPTION_IN_PAGE_ERROR\nDescription:	The thread tried to access a page that was not present, and the system was unable to load the page. For example, this exception might occur if a network connection is lost while running a program over the network.",
		"Error code: EXCEPTION_INT_DIVIDE_BY_ZERO\nDescription: The thread tried to divide an integer value by an integer divisor of zero.",
		"Error code: EXCEPTION_INT_OVERFLOW\nDescription: The result of an integer operation caused a carry out of the most significant bit of the result.",
		"Error code: EXCEPTION_INVALID_DISPOSITION\nDescription: An exception handler returned an invalid disposition to the exception dispatcher. Programmers using a high-level language such as C should never encounter this exception.",
		"Error code: EXCEPTION_NONCONTINUABLE_EXCEPTION\nDescription: The thread tried to continue execution after a noncontinuable exception occurred.",
		"Error code: EXCEPTION_PRIV_INSTRUCTION\nDescription: The thread tried to execute an instruction whose operation is not allowed in the current machine mode.",
		"Error code: EXCEPTION_SINGLE_STEP\nDescription: A trace trap or other single-instruction mechanism signaled that one instruction has been executed.",
		"Error code: EXCEPTION_STACK_OVERFLOW\nDescription: The thread used up its stack.",
		"Error code: ?????\nDescription: Unknown exception."
	};

	DEBUG_LOG( ("Dump exception info") );
	CONTEXT *context = e_info->ContextRecord;
	/*
	** The following are set for access violation only
	*/
	int access_read_write=-1;
	unsigned long access_address = 0;
	AsciiString msg;

// DOUBLE_DEBUG does a DEBUG_LOG, and concats to g_LastErrorDump.  jba.
#define DOUBLE_DEBUG(x) { msg.format x; g_LastErrorDump.concat(msg); DEBUG_LOG( x ); }

	if ( e_info->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION )
	{
		DOUBLE_DEBUG (("Exception is access violation"));
		access_read_write = e_info->ExceptionRecord->ExceptionInformation[0];  // 0=read, 1=write
		access_address = e_info->ExceptionRecord->ExceptionInformation[1];
	}
	else
	{
		DOUBLE_DEBUG (("Exception code is %x", e_info->ExceptionRecord->ExceptionCode));
	}
	Int *winMainAddr = (Int *)WinMain;
	DOUBLE_DEBUG(("WinMain at %x", winMainAddr));
	/*
	** Match the exception type with the error string and print it out
	*/
	int i=0;
	for ( ; _codes[i] != 0xffffffff ; i++ )
	{
		if ( _codes[i] == e_info->ExceptionRecord->ExceptionCode )
		{
			DEBUG_LOG ( ("Found exception description") );
			break;
		}
	}
	DOUBLE_DEBUG( ("%s", _code_txt[i]));
	/** For access violations, print out the violation address and if it was read or write.
	*/
	if ( e_info->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION )
	{
		if ( access_read_write )
		{
			DOUBLE_DEBUG( ("Access address:%08X was written to.", access_address));
		}
		else
		{
			DOUBLE_DEBUG( ("Access address:%08X was read from.", access_address));
		}
	}

	DOUBLE_DEBUG (("\nStack Dump:"));
	DOUBLE_DEBUG (("\nDetails:"));
	DOUBLE_DEBUG (("Register dump..."));

#if defined(GENONLINE)
	char scrap[512] = {};
#else
	char scrap[512];
#endif
	unsigned char *eip_ptr;
	// GenOnline @fix bobtista 12/06/2026 x64 _CONTEXT uses R* registers; the legacy x86
	// register dump truncates the 64-bit IP only for the legacy StackDumpFromContext call (the real
	// x64 walk uses RtlCaptureContext/StackWalk64 above), the dump itself prints the full registers.
#if defined(_M_X64) || defined(__x86_64__)
	StackDumpFromExceptionContext(context);

	/*
	** Dump the registers.
	*/
	DOUBLE_DEBUG ( ( "Rip:%016llX\tRsp:%016llX\tRbp:%016llX", context->Rip, context->Rsp, context->Rbp));
	DOUBLE_DEBUG ( ( "Rax:%016llX\tRbx:%016llX\tRcx:%016llX", context->Rax, context->Rbx, context->Rcx));
	DOUBLE_DEBUG ( ( "Rdx:%016llX\tRsi:%016llX\tRdi:%016llX", context->Rdx, context->Rsi, context->Rdi));
	DOUBLE_DEBUG ( ( "EFlags:%08X ", context->EFlags));
	DOUBLE_DEBUG ( ( "CS:%04x  SS:%04x  DS:%04x  ES:%04x  FS:%04x  GS:%04x", context->SegCs, context->SegSs, context->SegDs, context->SegEs, context->SegFs, context->SegGs));

	/*
	** Dump the bytes at RIP. This will make it easier to match the crash address with later versions of the game.
	*/
	DOUBLE_DEBUG ( ("RIP bytes dump..."));
	wsprintf (scrap, "\nBytes at CS:RIP (%016llX)  : ", context->Rip);
	eip_ptr = (unsigned char *) (context->Rip);
#else
	StackDumpFromContext(context->Eip, context->Esp, context->Ebp, nullptr);

	/*
	** Dump the registers.
	*/
	DOUBLE_DEBUG ( ( "Eip:%08X\tEsp:%08X\tEbp:%08X", context->Eip, context->Esp, context->Ebp));
	DOUBLE_DEBUG ( ( "Eax:%08X\tEbx:%08X\tEcx:%08X", context->Eax, context->Ebx, context->Ecx));
	DOUBLE_DEBUG ( ( "Edx:%08X\tEsi:%08X\tEdi:%08X", context->Edx, context->Esi, context->Edi));
	DOUBLE_DEBUG ( ( "EFlags:%08X ", context->EFlags));
	DOUBLE_DEBUG ( ( "CS:%04x  SS:%04x  DS:%04x  ES:%04x  FS:%04x  GS:%04x", context->SegCs, context->SegSs, context->SegDs, context->SegEs, context->SegFs, context->SegGs));

	/*
	** Dump the bytes at EIP. This will make it easier to match the crash address with later versions of the game.
	*/
	DOUBLE_DEBUG ( ("EIP bytes dump..."));
	wsprintf (scrap, "\nBytes at CS:EIP (%08X)  : ", context->Eip);
	eip_ptr = (unsigned char *) (context->Eip);
#endif
	char bytestr[32];

	for (int c = 0 ; c < 32 ; c++)
	{
		if (IsBadReadPtr(eip_ptr, 1))
		{
#if defined(GENONLINE)
			strlcat(scrap, "?? ", ARRAY_SIZE(scrap));
#else
			lstrcat (scrap, "?? ");
#endif
		}
		else
		{
			sprintf (bytestr, "%02X ", *eip_ptr);
			strlcat(scrap, bytestr, ARRAY_SIZE(scrap));
		}
		eip_ptr++;
	}

	DOUBLE_DEBUG ( ( (scrap)));
	DEBUG_LOG(( "********** END EXCEPTION DUMP ****************" ));
	DEBUG_LOG_RAW(("\n"));
}


#if defined(_MSC_VER) && defined(_M_IX86)
#pragma optimize("", on)
#endif

#pragma pack(pop)

#endif

