#include "string.h"
#include "memory.h" // MemoryCopy

/*
 * Helpers
 */

static b32 DigitValueForBase(u8 c, u32 base, u32* value)
{
	ASSERT(base <= 36);

	if(AsciiIsDigit(c))
	{
		*value = c - '0';

		return *value < base;
	}

	if(AsciiIsAlpha(c))
	{
		*value = AsciiToUpper(c) - 'A' + 10;

		return *value < base;
	}

	return false;
}

/*
 * String interface
 */

b32 CALL AsciiIsDigitForBase(u32 c, u32 base)
{
	ASSERT(base <= 36);

	if(AsciiIsDigit(c))
		return c - '0' < base;

	if(AsciiIsAlpha(c))
		return AsciiToUpper(c) - 'A' + 10 < base;

	return false;
}

u8* CALL StringBufferPushRaw(StringBuffer* buffer, usize size)
{
	u8* result = NULL;

	if(buffer->size - buffer->used >= size)
	{
		result = buffer->data + buffer->used;
		buffer->used += size;
	}

	return result;
}

String CALL StringBufferPush(StringBuffer* buffer, String str)
{
	usize pushSize = buffer->size - buffer->used;
	pushSize = MIN(str.len, pushSize);
	ASSERT(pushSize == str.len);

	MemoryCopy(buffer->data + buffer->used, str.data, pushSize);
	buffer->used += pushSize;

	return MakeString(buffer->data + buffer->used - pushSize, pushSize);
}

void CALL StringBufferClear(StringBuffer* buffer)
{
	buffer->used = 0;
}

usize CALL CStringLength(const char* str)
{
	const char* p = str;

	while(*p)
		++p;

	return (usize)(p - str);
}

String CALL StringFromCString(const char* cStr)
{
	String result;
	result.data = (const u8*)cStr;
	result.len  = CStringLength(cStr);
	return result;
}

String CALL StringMid(String str, usize first, usize count)
{
	if(first >= str.len)
		return MakeString(str.data + str.len, 0);

	str.data += first;
	str.len   = str.len - first;
	str.len   = MIN(str.len, count);

	return str;
}

String CALL StringLeft(String str, usize count)
{
	str.len = MIN(str.len, count);
	return str;
}

String CALL StringRight(String str, usize count)
{
	const usize len = MIN(str.len, count);
	str.data += str.len - len;
	str.len   = len;
	return str;
}

String CALL StringTrimLeft(String str)
{
	while(str.len > 0 && AsciiIsWhitespace(*str.data))
	{
		++str.data;
		--str.len;
	}

	return str;
}

String CALL StringTrimRight(String str)
{
	while(str.len > 0 && AsciiIsWhitespace(str.data[str.len - 1]))
		--str.len;

	return str;
}

String CALL StringTrim(String str)
{
	return StringTrimRight(StringTrimLeft(str));
}

i32 CALL StringCompare(String s1, String s2)
{
	i32 result = 0;

	for(usize i = 0; i < MIN(s1.len, s2.len); ++i)
	{
		if(s1.data[i] != s2.data[i])
		{
			result = s1.data[i] - s2.data[i];
			break;
		}
	}

	if(result == 0)
	{
		if(s1.len > s2.len)
			result = 1;
		else if(s1.len < s2.len)
			result = -1;
	}

	return result;
}

i32 CALL StringCompareCaseInsensitive(String s1, String s2)
{
	i32 result  = 0;
	u32 s1Index = 0;
	u32 s2Index = 0;

	for(;;)
	{
		if(s1Index >= s1.len || s2Index >= s2.len)
			break;

		u32 lower1 = Latin1ToLower(Utf8ToCodepoint(s1.data + s1Index));
		u32 lower2 = Latin1ToLower(Utf8ToCodepoint(s2.data + s2Index));

		if(lower1 != lower2)
		{
			result = (i32)lower1 - (i32)lower2;
			break;
		}

		s1Index += Utf8CharSize(s1.data[s1Index]);
		s2Index += Utf8CharSize(s2.data[s2Index]);
	}

	if(result == 0)
	{
		if(s1.len > s2.len)
			result = 1;
		else if(s1.len < s2.len)
			result = -1;
	}

	return result;
}

b32 CALL StringEqual(String s1, String s2)
{
	return s1.len == s2.len && StringCompare(s1, s2) == 0;
}

b32 CALL StringEqualCaseInsensitive(String s1, String s2)
{
	return s1.len == s2.len && StringCompareCaseInsensitive(s1, s2) == 0;
}

b32 CALL StringStartsWith(String str, String start)
{
	return start.len <= str.len && StringEqual(StringLeft(str, start.len), start);
}

b32 CALL StringStartsWithCaseInsensitive(String str, String start)
{
	return start.len <= str.len && StringEqualCaseInsensitive(StringLeft(str, start.len), start);
}

b32 CALL StringEndsWith(String str, String end)
{
	return end.len <= str.len && StringEqual(StringRight(str, end.len), end);
}

b32 CALL StringEndsWithCaseInsensitive(String str, String end)
{
	return end.len <= str.len && StringEqualCaseInsensitive(StringRight(str, end.len), end);
}

b32 CALL StringContains(String s1, String s2)
{
	return StringFind(s1, s2) >= 0;
}

b32 CALL StringContainsCaseInsensitive(String s1, String s2)
{
	return StringFindCaseInsensitive(s1, s2) >= 0;
}

isize CALL StringFind(String haystack, String needle)
{
	if(needle.len > haystack.len)
		return INVALID_INDEX;

	if(needle.len == 0)
		return 0;

	const u8 first = needle.data[0];
	const u8 last  = needle.data[needle.len - 1];

	for(usize i = 0; i <= haystack.len - needle.len; i += Utf8CharSize(*(haystack.data + i)))
	{
		if(haystack.data[i] == first &&
		   (needle.len == 1 || (haystack.data[i + needle.len - 1] == last &&
		                        (needle.len == 2 || StringEqual(needle, MakeString(haystack.data + i, needle.len))))
		  ))
		{
			return (isize)i;
		}
	}

	return INVALID_INDEX;
}

isize CALL StringFindCaseInsensitive(String haystack, String needle)
{
	if(needle.len > haystack.len)
		return INVALID_INDEX;

	if(needle.len == 0)
		return 0;

	const u32 first = Latin1ToLower(Utf8ToCodepoint(needle.data));
	const u32 last  = Latin1ToLower(Utf8ToCodepoint(needle.data + needle.len - 1));

	for(usize i = 0; i <= haystack.len - needle.len; i += Utf8CharSize(*(haystack.data + i)))
	{
		if(Latin1ToLower(Utf8ToCodepoint(haystack.data + i)) == first &&
		   (needle.len == 1 || (Latin1ToLower(Utf8ToCodepoint(haystack.data + i + needle.len - 1)) == last &&
		                        (needle.len == 2 || StringEqualCaseInsensitive(needle, MakeString(haystack.data + i, needle.len))))
		  ))
		{
			return (isize)i;
		}
	}

	return INVALID_INDEX;
}

String CALL StringToUpper(String str, StringBuffer* buffer)
{
	u8*   data     = buffer->data + buffer->used;
	usize length   = 0;
	u8    utf8Char[4];
	u32   charSize;

	for(usize i = 0; i < str.len; i += charSize)
	{
		charSize = Utf8FromCodepoint(Latin1ToUpper(Utf8ToCodepoint(str.data + i)), utf8Char);

		if(buffer->used + charSize >= buffer->size)
			break;

		for(usize c = 0; c < charSize; ++c)
			buffer->data[length + c] = utf8Char[c];

		length       += charSize;
		buffer->used += charSize;
	}

	return MakeString(data, length);
}

String CALL StringToLower(String str, StringBuffer* buffer)
{
	u8*   data     = buffer->data + buffer->used;
	usize length   = 0;
	u8    utf8Char[4];
	u32   charSize;

	for(usize i = 0; i < str.len; i += charSize)
	{
		charSize = Utf8FromCodepoint(Latin1ToLower(Utf8ToCodepoint(str.data + i)), utf8Char);

		if(buffer->used + charSize >= buffer->size)
			break;

		for(usize c = 0; c < charSize; ++c)
			buffer->data[length + c] = utf8Char[c];

		length       += charSize;
		buffer->used += charSize;
	}

	return MakeString(data, length);
}

String CALL StringConcat(String s1, String s2, StringBuffer* buffer)
{
	usize copySize;
	usize resultSize;

	if(s1.data != buffer->data + buffer->used - s1.len)
	{
		copySize = buffer->size - buffer->used;
		copySize = MIN(s1.len, copySize);
		MemoryCopy(buffer->data + buffer->used, s1.data, copySize);
		buffer->used += copySize;
		resultSize = copySize;
	}
	else
	{
		resultSize = s1.len;
	}

	copySize = buffer->size - buffer->used;
	copySize = MIN(s2.len, copySize);
	MemoryCopy(buffer->data + buffer->used, s2.data, copySize);
	buffer->used += copySize;
	resultSize += copySize;

	return MakeString(buffer->data + buffer->used - resultSize, resultSize);
}

String CALL StringReplace(String pattern, String replacement, String str, StringBuffer* buffer)
{
	if(pattern.len == 0)
		return StringBufferPush(buffer, str);

	String result = MakeString(buffer->data + buffer->used, 0);

	for(isize index = StringFind(str, pattern); index >= 0; index = StringFind(str, pattern))
	{
		result.len += StringBufferPush(buffer, StringLeft(str, (usize)index)).len;
		result.len += StringBufferPush(buffer, replacement).len;
		str = StringRight(str, str.len - (usize)index - pattern.len);
	}

	result.len += StringBufferPush(buffer, str).len;

	return result;
}

String CALL StringReplaceCaseInsensitive(String pattern, String replacement, String str, StringBuffer* buffer)
{
	if(pattern.len == 0)
		return StringBufferPush(buffer, str);

	String result = MakeString(buffer->data + buffer->used, 0);

	for(isize index = StringFindCaseInsensitive(str, pattern); index >= 0; index = StringFindCaseInsensitive(str, pattern))
	{
		result.len += StringBufferPush(buffer, StringLeft(str, (usize)index)).len;
		result.len += StringBufferPush(buffer, replacement).len;
		str = StringRight(str, str.len - (usize)index - pattern.len);
	}

	result.len += StringBufferPush(buffer, str).len;

	return result;
}

String CALL StringEscape(String str, StringBuffer* buffer)
{
	usize bufferSize = buffer->size - buffer->used;

	bufferSize = MIN(bufferSize, str.len);

	u8*   dest      = StringBufferPushRaw(buffer, bufferSize);
	usize destIndex = 0;
	u32   extraChars = 0;

	for(usize i = 0; i < str.len; ++i)
	{
		u8 ch;

		switch(str.data[i])
		{
		case 0x0:
			ch = '0';
			break;
		case 0x7:
			ch = 'a';
			break;
		case 0x8:
			ch = 'b';
			break;
		case 0x9:
			ch = 't';
			break;
		case 0xa:
			ch = 'n';
			break;
		case 0xb:
			ch = 'v';
			break;
		case 0xc:
			ch = 'f';
			break;
		case 0xd:
			ch = 'r';
			break;
		case 0x1b:
			ch = 'e';
			break;
		case 0x22:
			ch = '\"';
			break;
		case 0x27:
			ch = '\'';
			break;
		case 0x5c:
			ch = '\\';
			break;
		default:
			ch = 0;
		}

		if(destIndex + !!ch >= bufferSize)
		{
			if(extraChars == 0 || !StringBufferPushRaw(buffer, extraChars))
				break; // Ran out of space in the buffer so just return

			bufferSize += extraChars;
			extraChars  = 0;
		}

		if(ch)
		{
			dest[destIndex] = '\\';
			dest[destIndex + 1] = ch;
			destIndex += 2;
			++extraChars;
		}
		else
		{
			dest[destIndex] = str.data[i];
			++destIndex;
		}
	}

	return MakeString(dest, destIndex);
}

String CALL StringUnescape(String str, StringBuffer* buffer)
{
	usize bufferSize = buffer->size - buffer->used;

	bufferSize = MIN(bufferSize, str.len);

	u8*   dest      = StringBufferPushRaw(buffer, bufferSize);
	usize destIndex = 0;

	for(usize i = 0; i < str.len; ++i)
	{
		u8  chars[4];
		u32 charCount = 1; // This will almost always be the case unless overridden by the assignment to the result of CodepointToUtf8

		if(str.data[i] == '\\' && i + 1 < str.len)
		{
			++i; // Skip '\'

			switch(str.data[i])
			{
			case '0':
			case '1':
			case '2':
			case '3':
			case '4':
			case '5':
			case '6':
			case '7':
				{
					u32 digitValue = 0;
					u32 charValue  = 0;
					u32 maxDigits  = 3;

					while(maxDigits > 0 && i < str.len && DigitValueForBase(str.data[i], 8, &digitValue))
					{
						charValue *= 8;
						charValue += digitValue;
						++i;
						--maxDigits;
					}

					chars[0] = (u8)charValue;
					break;
				}
			case 'a':
				chars[0] = 0x7;
				break;
			case 'b':
				chars[0] = 0x8;
				break;
			case 't':
				chars[0] = 0x9;
				break;
			case 'n':
				chars[0] = 0xa;
				break;
			case 'v':
				chars[0] = 0xb;
				break;
			case 'f':
				chars[0] = 0xc;
				break;
			case 'r':
				chars[0] = 0xd;
				break;
			case 'e':
				chars[0] = 0x1b;
				break;
			case '\"':
				chars[0] = 0x22;
				break;
			case '\'':
				chars[0] = 0x27;
				break;
			case '\\':
				chars[0] = 0x5c;
				break;
			case 'x':
			{
					u32 digitValue;

					if(i + 1 < str.len && DigitValueForBase(str.data[i + 1], 16, &digitValue))
					{
						u32 charValue = 0;

						do
						{
							++i;
							charValue *= 16;
							charValue += digitValue;
						}
						while(i + 1 < str.len && DigitValueForBase(str.data[i + 1], 16, &digitValue));

						chars[0] = (u8)charValue;
					}
					else
					{
						chars[0] = str.data[i];
					}

					break;
				}
			case 'u':
			case 'U':
			{
					u32 digitValue;

					if(i + 1 < str.len && DigitValueForBase(str.data[i + 1], 16, &digitValue))
					{
						u32 remainingDigits = str.data[i] == 'u' ? 4 : 8;
						u32 codepoint = 0;

						do
						{
							++i;
							codepoint *= 16;
							codepoint += digitValue;
							--remainingDigits;
						}
						while(remainingDigits > 0 && i + 1 < str.len && DigitValueForBase(str.data[i + 1], 16, &digitValue));

						charCount = Utf8FromCodepoint(codepoint, chars);
					}
					else
					{
						chars[0] = str.data[i];
					}

					break;
				}
			default:
				chars[0] = str.data[i];
			}
		}
		else
		{
			chars[0] = str.data[i];
		}

		if(destIndex + charCount - 1 >= bufferSize)
		{
			if(!StringBufferPushRaw(buffer, destIndex + charCount - bufferSize))
				break;
		}

		MemoryCopy(dest + destIndex, chars, charCount);
		destIndex += charCount;
	}

	return MakeString(dest, destIndex);
}

String CALL StringFormat(StringBuffer* buffer, String fmt, String* args, u32 argCount)
{
	String result = MakeString(buffer->data + buffer->used, 0);

	for(isize index = StringFind(fmt, STR("%")); index >= 0; index = StringFind(fmt, STR("%")))
	{
		u32 digitCount = 0;

		if((usize)index + 1 < fmt.len && fmt.data[index + 1] == '%') // '%%' is expanded to a single '%'
		{
			++index;
			result.len += StringBufferPush(buffer, StringLeft(fmt, (usize)index)).len;
		}
		else
		{
			u32 argIndex = 0;

			for(usize i = (usize)index + 1; i < fmt.len && AsciiIsDigit(fmt.data[i]); ++i)
			{
				argIndex *= 10;
				argIndex += fmt.data[i] - '0';
				++digitCount;
			}

			if(argIndex >= 1 && argIndex <= argCount)
			{
				result.len += StringBufferPush(buffer, StringLeft(fmt, (usize)index)).len;
				result.len += StringBufferPush(buffer, args[argIndex - 1]).len;
			}
			else
			{
				result.len += StringBufferPush(buffer, StringLeft(fmt, (usize)index + digitCount + 1)).len;
			}
		}

		fmt = StringRight(fmt, fmt.len - (usize)index - digitCount - 1);
	}

	result.len += StringBufferPush(buffer, fmt).len;

	return result;
}

String CALL StringFormat1(StringBuffer* buffer, String fmt, String arg)
{
	return StringFormat(buffer, fmt, &arg, 1);
}

String CALL StringFormat2(StringBuffer* buffer, String fmt, String arg1, String arg2)
{
	String args[2];
	args[0] = arg1;
	args[1] = arg2;
	return StringFormat(buffer, fmt, args, 2);
}

String CALL StringFormat3(StringBuffer* buffer, String fmt, String arg1, String arg2, String arg3)
{
	String args[3];
	args[0] = arg1;
	args[1] = arg2;
	args[2] = arg3;
	return StringFormat(buffer, fmt, args, 3);
}

String CALL StringFormat4(StringBuffer* buffer, String fmt, String arg1, String arg2, String arg3, String arg4)
{
	String args[4];
	args[0] = arg1;
	args[1] = arg2;
	args[2] = arg3;
	args[3] = arg4;
	return StringFormat(buffer, fmt, args, 4);
}

// Hash function from https://stackoverflow.com/a/7666577/5257359
// Good enough for now...

u32 CALL StringHash(String str)
{
	u32 hash = 5381;

	for(usize i = 0; i < str.len; ++i)
		hash = ((hash << 5) + hash) + str.data[i];

	return hash;
}

u32 CALL StringHashCaseInsensitive(String str)
{
	u32 hash = 5381;

	for(usize i = 0; i < str.len; i += Utf8CharSize(str.data[i]))
		hash = ((hash << 5) + hash) + Latin1ToLower(Utf8ToCodepoint(str.data + i));

	return hash;
}

String CALL PathFileExtension(String path)
{
	for(usize i = path.len; i > 0; --i)
	{
		if(path.data[i - 1] == '.')
			return MakeString(path.data + i, path.len - i);

		if(IsPathSeparator(path.data[i - 1]))
			break;
	}

	return MakeString(path.data + path.len, 0);
}

String CALL PathFileName(String path)
{
	for(usize i = path.len; i > 0; --i)
	{
		if(IsPathSeparator(path.data[i - 1]))
			return MakeString(path.data + i, path.len - i);
	}

	return path;
}

String CALL PathBaseName(String path)
{
	for(usize i = path.len; i > 0; --i)
	{
		if(path.data[i - 1] == '.')
			return MakeString(path.data, i - 1);

		if(IsPathSeparator(path.data[i - 1]))
			break;
	}

	return path;
}

String CALL PathWithoutFileName(String path)
{
	for(usize i = path.len; i > 0; --i)
	{
		if(IsPathSeparator(path.data[i - 1]))
			return MakeString(path.data, i);
	}

	return MakeString(path.data, 0);
}

String CALL PathConcat(String p1, String p2, StringBuffer* buffer)
{
	String result;

	if(p1.len > 0 && !IsPathSeparator(p1.data[p1.len - 1]) && (p2.len == 0 || !IsPathSeparator(p2.data[0])))
	{
		result = StringConcat(p1, STR("/"), buffer);
		result = StringConcat(result, p2, buffer);
	}
	else if(p1.len > 0 && p2.len > 0 && IsPathSeparator(p1.data[p1.len - 1]) && IsPathSeparator(p2.data[0]))
	{
		result = StringConcat(p1, StringRight(p2, p2.len - 1), buffer);
	}
	else
	{
		result = StringConcat(p1, p2, buffer);
	}

	return result;
}

static u64 StringToU64Impl(String str, u32 base, StringToNumberError* error, b32 isSigned)
{
	str = StringTrimLeft(str);

	if(str.len == 0)
	{
		if(error)
			*error = StringToNumberError_Syntax;

		return 0;
	}

	b32 isNegative = 0;

	if(*str.data == '-' || *str.data == '+')
	{
		isNegative = *str.data == '-';
		++str.data;
		--str.len;
		str = StringTrimLeft(str);

		if(str.len == 0)
		{
			if(error)
				*error = StringToNumberError_Syntax;

			return 0;
		}
	}

	if(base == 0)
	{
		if(str.len >= 2 && *str.data == '0')
		{
			// Detect base from prefix
			switch(Latin1ToLower(str.data[1]))
			{
			case 'x':
				base = 16;
				break;
			case 'o':
				base = 8;
				break;
			case 'b':
				base = 2;
				break;
			default:
				base = 10;
			}

			if(base != 10)
			{
				// Strip prefix if a valid one was found
				str.len -= 2;
				str.data += 2;
			}
		}
		else if(AsciiIsDigit(*str.data))
		{
			base = 10;
		}
		else
		{
			if(error)
				*error = StringToNumberError_Syntax;

			return 0;
		}
	}
	else if(str.len >= 2 && str.data[0] == '0' &&
	        ((base == 16 && (str.data[1] == 'x' || str.data[1] == 'X')) ||
	         (base == 8 && (str.data[1] == 'o' || str.data[1] == 'O')) ||
	         (base == 2 && (str.data[1] == 'b' || str.data[1] == 'B'))))
	{
	  // Strip optional base prefix
		str.len -= 2;
		str.data += 2;
	}

	if(base < 2 || base > 36)
	{
		if(error)
			*error = StringToNumberError_InvalidBase;

		return 0;
	}

	u64 result = 0;
	u32 digitValue;

	while(str.len && DigitValueForBase(*str.data, base, &digitValue))
	{
		u64 overflowCheck = result;

		result *= base;

		if(result < overflowCheck)
		{
			if(error)
				*error = StringToNumberError_Overflow;

			return 0;
		}

		result += digitValue;

		if(isSigned && result > (u64)I64_MAX + isNegative)
		{
			if(error)
				*error = StringToNumberError_Overflow;

			return 0;
		}

		++str.data;
		--str.len;
	}

	if(isNegative)
		result = ~result + 1; // Same as -result but avoids compiler warning

	if(error)
		*error = StringToNumberError_NoError;

	return result;
}

i64 CALL StringToI64(String str, u32 base, StringToNumberError* error)
{
	return (i64)StringToU64Impl(str, base, error, true);
}

u64 CALL StringToU64(String str, u32 base, StringToNumberError* error)
{
	return StringToU64Impl(str, base, error, false);
}

f64 CALL StringToF64(String str, StringToNumberError* error)
{
	str = StringTrimLeft(str);

	if(str.len == 0)
	{
		if(error)
			*error = StringToNumberError_Syntax;

		return 0.0;
	}

	const b32 isSigned = str.data[0] == '-';

	if(isSigned)
	{
		++str.data;
		--str.len;
	}
	else if(str.data[0] == '+')
	{
		++str.data;
		--str.len;
	}

	str = StringTrimLeft(str);

	if(str.len == 0)
	{
		if(error)
			*error = StringToNumberError_Syntax;

		return 0.0;
	}

	if(StringEqualCaseInsensitive(StringLeft(str, 3), STR("inf")))
		return isSigned ? -INF : INF;

	if(StringEqualCaseInsensitive(StringLeft(str, 3), STR("nan")))
		return NAN;

	usize digitCount = 0;
	f64   result;

	while(digitCount < str.len && AsciiIsDigit(str.data[digitCount]))
		++digitCount;

	StringToNumberError tempError;

	if(digitCount == 0 && str.data[0] == '.')
	{
		result = 0.0;
	}
	else
	{
		result = (f64)StringToU64(StringLeft(str, digitCount), 10, &tempError);

		if(tempError != StringToNumberError_NoError)
		{
			if(error)
				*error = tempError;

			return 0.0;
		}
	}

	if(digitCount < str.len && str.data[digitCount] == '.')
	{
		str = StringRight(str, str.len - digitCount - 1);

		digitCount = 0;

		while(digitCount < str.len && AsciiIsDigit(str.data[digitCount]))
			++digitCount;

		if(digitCount > 0)
		{
			f64 fractionalPart = (f64)StringToU64(StringLeft(str, digitCount), 10, &tempError);

			if(tempError != StringToNumberError_NoError)
			{
				if(error)
					*error = tempError;

				return 0.0;
			}

			for(u32 i = 0; i < digitCount; ++i)
				fractionalPart *= 0.1;

			result += fractionalPart;
		}
	}

	if(digitCount < str.len && (str.data[digitCount] == 'e' || str.data[digitCount] == 'E'))
	{
		str = StringRight(str, str.len - digitCount - 1);

		i64 exponent = StringToI64(str, 10, &tempError);

		if(tempError != StringToNumberError_NoError)
		{
			if(error)
				*error = tempError;

			return 0.0;
		}

		while(exponent > 0)
		{
			--exponent;
			result *= 10;
		}

		while(exponent < 0)
		{
			++exponent;
			result *= 0.1;
		}
	}

	if(isSigned)
		result = -result;

	if(error)
		*error = StringToNumberError_NoError;

	return result;
}

static String U64ToStringImpl(u64 number, u32 base, StringBuffer* buffer, b32 isSigned)
{
	ASSERT(base >= 2 && base <= 36);

	if(base < 2 || base > 36)
		return StringBufferPush(buffer, STR(""));

	u8  tempBuffer[65]; // Worst-case scenario: base 2 + sign = 65 chars
	u32 size = 0;

	do
	{
		const u64 remainder = number % base;
		number /= base;
		tempBuffer[ARRAY_COUNT(tempBuffer) - 1 - size] = (u8)"0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"[remainder];
		++size;
	}
	while(number > 0);

	if(isSigned)
	{
		tempBuffer[ARRAY_COUNT(tempBuffer) - 1 - size] = '-';
		++size;
	}

	String result       = {0};
	u8*    resultBuffer = StringBufferPushRaw(buffer, size);

	if(resultBuffer)
	{
		MemoryCopy(resultBuffer, &tempBuffer[ARRAY_COUNT(tempBuffer) - size], size);
		result = MakeString(resultBuffer, size);
	}

	return result;
}

String CALL I64ToString(i64 number, u32 base, StringBuffer* buffer)
{
	const b32 isSigned = number < 0;
	return U64ToStringImpl(isSigned ? (u64)-number : (u64)number, base, buffer, isSigned);
}

String CALL U64ToString(u64 number, u32 base, StringBuffer* buffer)
{
	return U64ToStringImpl(number, base, buffer, false);
}

String CALL F64ToString(f64 number, u32 precision, StringBuffer* buffer)
{
	// Avoid f64 to u64 conversion on windows x86 which requires __ftoul2_legacy to be defined by using u32 as the max type
#if OS_WINDOWS && ARCH_X86
	typedef u32 max_int_type;
	const   u32 maxIntValue = U32_MAX;
#else
	typedef u64 max_int_type;
	const   u64 maxIntValue = U64_MAX;
#endif

	if(IS_NAN(number))
		return StringBufferPush(buffer, STR("nan"));

	b32 isSigned = false;

	if(number < 0)
	{
		isSigned = true;
		number = -number;
	}

	// Not correct but it is just assumed that all floats are < U64_MAX which they are in pretty much any real use case
	if(number > (f64)maxIntValue)
		return StringBufferPush(buffer, isSigned ? STR("-inf") : STR("inf"));

	String result = MakeString(buffer->data, 0);

	if(isSigned)
		result.len += StringBufferPush(buffer, STR("-")).len;

	result.len += U64ToString((max_int_type)number, 10, buffer).len;

	if(precision > 0)
	{
		f64 fractionalPart = number - (f64)(max_int_type)number;

		precision = MIN(precision, 20); // 20 is the max length of U64

		while(precision > 0 && fractionalPart * 10 < (f64)maxIntValue)
		{
			fractionalPart *= 10;
			--precision;
		}

		result.len += StringBufferPush(buffer, STR(".")).len;
		result.len += U64ToString((max_int_type)fractionalPart, 10, buffer).len;
	}

	return result;
}

u32 CALL Utf8ToCodepoint(const u8* ch)
{
	u32 size = Utf8CharSize(*ch);
	u32 result;

	switch(size)
	{
	case 1:
		result = *ch;
		break;
	case 2:
		result = (u32)((ch[0] & 0x1F) << 6 | (ch[1] & 0x3F));
		break;
	case 3:
		result = (u32)((ch[0] & 0xF) << 12 | (ch[1] & 0x3F) << 6 | (ch[2] & 0x3F));
		break;
	case 4:
		result = (u32)((ch[0] & 0x7) << 18 | (ch[1] & 0x3F) << 12 | (ch[2] & 0x3F) << 6 | (ch[3] & 0x3F));
		break;
	default:
		result = '?';
	}

	return result;
}

u32 CALL Utf8FromCodepoint(u32 codepoint, u8* buffer)
{
	u32 size;

	if(codepoint < 0x80)
	{
		buffer[0] = (u8)codepoint;
		size = 1;
	}
	else if(codepoint < 0x800)
	{
		buffer[0] = (u8)(0xC0 | ((codepoint >> 6) & 0x1F));
		buffer[1] = (u8)(0x80 | (codepoint & 0x3F));
		size = 2;
	}
	else if(codepoint < 0x10000)
	{
		buffer[0] = (u8)(0xE0 | ((codepoint >> 12) & 0xF));
		buffer[1] = (u8)(0x80 | ((codepoint >> 6) & 0x3F));
		buffer[2] = (u8)(0x80 | (codepoint & 0x3F));
		size = 3;
	}
	else if(codepoint < 0x200000)
	{
		buffer[0] = (u8)(0xF0 | ((codepoint >> 18) & 0x7));
		buffer[1] = (u8)(0x80 | ((codepoint >> 12) & 0x3F));
		buffer[2] = (u8)(0x80 | ((codepoint >> 6) & 0x3F));
		buffer[3] = (u8)(0x80 | (codepoint & 0x3F));
		size = 4;
	}
	else
	{
		buffer[0] = '?';
		size = 1;
	}

	return size;
}
