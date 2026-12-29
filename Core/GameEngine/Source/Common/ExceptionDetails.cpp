#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/ExceptionDetails.h"

#include "Common/Errors.h"

#include <cstring>
#include <exception>
#include <format>
#include <string>

namespace
{

constexpr int THROW_FRAMES = 12;
constexpr size_t TYPE_NAME_SIZE = 96;

// The last exception thrown on this thread. A rethrow keeps the site of the original throw.
struct ThrowSite
{
	void *frames[THROW_FRAMES];
	int count;
	char typeName[TYPE_NAME_SIZE];
};

thread_local ThrowSite t_lastThrow = {};

#if defined(_WIN32)

// The code Visual C++ raises for every throw, the letters msc after 0xE0.
constexpr DWORD CPP_EXCEPTION_CODE = 0xE06D7363;
constexpr ULONG_PTR CPP_EXCEPTION_MAGIC = 0x19930520;

PVOID s_recorder = nullptr;

// The layout Visual C++ gives a thrown type. On 64 bit the pointers are offsets from the image base.
struct TypeDescriptorLayout
{
	const void *vtable;
	void *spare;
	char name[1];
};

#if defined(_WIN64)
typedef int RttiRef;
#else
typedef const void *RttiRef;
#endif

struct CatchableTypeLayout
{
	unsigned properties;
	RttiRef type;
};

struct CatchableTypeArrayLayout
{
	int count;
	RttiRef types[1];
};

struct ThrowInfoLayout
{
	unsigned attributes;
	RttiRef unwind;
	RttiRef forwardCompat;
	RttiRef catchableTypes;
};

template <typename T>
const T *resolve(RttiRef ref, ULONG_PTR imageBase)
{
#if defined(_WIN64)
	return ref != 0 ? reinterpret_cast<const T *>(imageBase + ref) : nullptr;
#else
	(void)imageBase;
	return static_cast<const T *>(ref);
#endif
}

// Copies the decorated name of the thrown type, such as .?AVout_of_range@std@@, or leaves it empty.
void copyTypeName(const EXCEPTION_RECORD *record, char *out)
{
	out[0] = '\0';
	const ULONG_PTR imageBase = record->NumberParameters > 3 ? record->ExceptionInformation[3] : 0;
	const ThrowInfoLayout *info = reinterpret_cast<const ThrowInfoLayout *>(record->ExceptionInformation[2]);
	const CatchableTypeArrayLayout *types = resolve<CatchableTypeArrayLayout>(info->catchableTypes, imageBase);
	if (types == nullptr || types->count <= 0)
		return;
	const CatchableTypeLayout *first = resolve<CatchableTypeLayout>(types->types[0], imageBase);
	const TypeDescriptorLayout *type = first != nullptr ? resolve<TypeDescriptorLayout>(first->type, imageBase) : nullptr;
	if (type == nullptr)
		return;
	strncpy_s(out, TYPE_NAME_SIZE, type->name, _TRUNCATE);
}

// Follows the frame chain from the throw within the stack of the thread. A frame built without a frame pointer ends the walk early.
// The count grows with every stored frame, so a walk that faults keeps the frames before the fault.
void walkFrames(const CONTEXT *context, ThrowSite &site)
{
#if defined(_M_ARM64)
	site.frames[site.count++] = reinterpret_cast<void *>(context->Pc);
#elif defined(_WIN64)
	CONTEXT caller = *context;
	// The copy leaves out the extended state that follows the original, so the unwinder must not look for it.
	caller.ContextFlags = CONTEXT_FULL;
	while (site.count < THROW_FRAMES && caller.Rip != 0)
	{
		site.frames[site.count++] = reinterpret_cast<void *>(caller.Rip);
		DWORD64 imageBase = 0;
		PRUNTIME_FUNCTION function = RtlLookupFunctionEntry(caller.Rip, &imageBase, nullptr);
		if (function == nullptr)
			break;
		void *handlerData = nullptr;
		DWORD64 establisherFrame = 0;
		RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, caller.Rip, function, &caller, &handlerData, &establisherFrame, nullptr);
	}
#else
	const NT_TIB *tib = reinterpret_cast<const NT_TIB *>(NtCurrentTeb());
	const ULONG_PTR low = reinterpret_cast<ULONG_PTR>(tib->StackLimit);
	const ULONG_PTR high = reinterpret_cast<ULONG_PTR>(tib->StackBase);
	site.frames[site.count++] = reinterpret_cast<void *>(context->Eip);
	ULONG_PTR frame = context->Ebp;
	while (site.count < THROW_FRAMES && frame >= low && frame + 2 * sizeof(ULONG_PTR) <= high && (frame & (sizeof(ULONG_PTR) - 1)) == 0)
	{
		const ULONG_PTR *slots = reinterpret_cast<const ULONG_PTR *>(frame);
		const ULONG_PTR returnAddress = slots[1];
		const ULONG_PTR next = slots[0];
		if (returnAddress == 0)
			break;
		site.frames[site.count++] = reinterpret_cast<void *>(returnAddress);
		if (next <= frame)
			break;
		frame = next;
	}
#endif
}

LONG CALLBACK recordThrow(EXCEPTION_POINTERS *pointers)
{
	const EXCEPTION_RECORD *record = pointers->ExceptionRecord;
	// a rethrow carries no throw info and keeps the site of the throw it repeats
	if (record->ExceptionCode != CPP_EXCEPTION_CODE || record->NumberParameters < 3
		|| record->ExceptionInformation[0] != CPP_EXCEPTION_MAGIC || record->ExceptionInformation[2] == 0)
	{
		return EXCEPTION_CONTINUE_SEARCH;
	}
	ThrowSite &site = t_lastThrow;
	// A walk that faults must not leave the frames of an earlier throw.
	site.count = 0;
	__try
	{
		copyTypeName(record, site.typeName);
	}
	__except (EXCEPTION_EXECUTE_HANDLER)
	{
		site.typeName[0] = '\0';
	}
	// The walk has its own guard, so a walk that faults keeps the type name.
	__try
	{
		walkFrames(pointers->ContextRecord, site);
	}
	__except (EXCEPTION_EXECUTE_HANDLER)
	{
	}
	return EXCEPTION_CONTINUE_SEARCH;
}

// The module and offset of an address, as in genonline_zerohour.exe+0x1a2b3c, which the symbols of the release resolve.
std::string describeAddress(void *address)
{
	HMODULE module = nullptr;
	if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCSTR>(address), &module))
		return std::format("0x{:x}", reinterpret_cast<ULONG_PTR>(address));
	char path[MAX_PATH] = {};
	GetModuleFileNameA(module, path, MAX_PATH);
	const char *name = strrchr(path, '\\');
	name = name != nullptr ? name + 1 : path;
	return std::format("{}+0x{:x}", name, reinterpret_cast<ULONG_PTR>(address) - reinterpret_cast<ULONG_PTR>(module));
}

// The frames inside the throw machinery of the runtime say nothing about the thrower.
bool isRuntimeFrame(const std::string &frame)
{
	return _strnicmp(frame.c_str(), "KERNELBASE.dll+", 15) == 0 || _strnicmp(frame.c_str(), "VCRUNTIME140.dll+", 17) == 0
		|| _strnicmp(frame.c_str(), "ucrtbase.dll+", 13) == 0 || _strnicmp(frame.c_str(), "ntdll.dll+", 10) == 0;
}

#endif

// Turns .?AVout_of_range@std@@ into std::out_of_range and .H into int, and keeps a name it does not know as it is.
std::string readableTypeName(const char *decorated)
{
	static const char *const builtins[][2] = {
		{ ".H", "int" }, { ".I", "unsigned int" }, { ".J", "long" }, { ".K", "unsigned long" },
		{ ".PBD", "const char *" }, { ".PAD", "char *" }, { ".PB_W", "const wchar_t *" }, { ".PA_W", "wchar_t *" },
	};
	for (const auto &builtin : builtins)
	{
		if (strcmp(decorated, builtin[0]) == 0)
			return builtin[1];
	}

	const char *name = decorated;
	if (strncmp(name, ".?AV", 4) == 0 || strncmp(name, ".?AU", 4) == 0)
		name += 4;
	else if (strncmp(name, ".?AW4", 5) == 0)
		name += 5;
	else
		return decorated;

	std::string scopes[8];
	int count = 0;
	std::string part;
	for (const char *c = name; *c != '\0'; ++c)
	{
		if (*c == '@')
		{
			if (part.empty())
				break;
			if (count < 8)
				scopes[count++] = part;
			part.clear();
		}
		else
		{
			part += *c;
		}
	}
	std::string result;
	for (int i = count - 1; i >= 0; --i)
	{
		result += scopes[i];
		if (i > 0)
			result += "::";
	}
	return result.empty() ? std::string(decorated) : result;
}

} // namespace

void InstallExceptionThrowRecorder()
{
#if defined(_WIN32)
	if (s_recorder == nullptr)
		s_recorder = AddVectoredExceptionHandler(1, recordThrow);
#endif
}

std::string DescribeCurrentException()
{
	// the rethrow below records nothing, so the site still belongs to the exception being handled
	const ThrowSite site = t_lastThrow;
	const std::string typeName = site.typeName[0] != '\0' ? readableTypeName(site.typeName) : std::string();

	std::string text;
	try
	{
		throw;
	}
	catch (const std::exception &e)
	{
		text = std::format("{}: {}", typeName.empty() ? "std::exception" : typeName, e.what());
	}
	catch (ErrorCode code)
	{
		text = std::format("ErrorCode 0x{:08X}", static_cast<UnsignedInt>(code));
	}
	catch (...)
	{
		text = typeName.empty() ? "an exception of unknown type" : typeName;
	}

#if defined(_WIN32)
	std::string frames;
	int shown = 0;
	for (int i = 0; i < site.count && shown < 8; ++i)
	{
		const std::string frame = describeAddress(site.frames[i]);
		if (shown == 0 && isRuntimeFrame(frame))
			continue;
		frames += shown == 0 ? frame : " < " + frame;
		++shown;
	}
	if (!frames.empty())
		text += ", thrown at " + frames;
#endif
	return text;
}
