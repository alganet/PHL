--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The zlib dictionary option converts its members as php does and refuses other types
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class Word { public function __toString(): string { return 'word'; } }
// The "dictionary" option is a string or an array of strings. Array members
// are converted as php converts a value for the user: an array warns and
// reads as "Array", an object with no __toString() is an Error, a Stringable
// one is its string. Any other dictionary is a TypeError -- and no other key
// of the options is read as a number unless php reads it.
$attempts = [
    'object member' => ['dictionary' => ['a', new stdClass]],
    'array member' => ['dictionary' => ['a', ['b']]],
    'scalar members' => ['dictionary' => ['a', 5, 1.5, true]],
    'Stringable member' => ['dictionary' => [new Word]],
    'int dictionary' => ['dictionary' => 5],
    'null dictionary' => ['dictionary' => null],
    'object dictionary' => ['dictionary' => new Word],
    'unknown keys' => ['colour' => new Word, 'size' => []],
];
foreach (['deflate_init', 'inflate_init'] as $fn) {
    foreach ($attempts as $label => $options) {
        try {
            echo "$fn $label: ", get_class($fn(ZLIB_ENCODING_DEFLATE, $options)), "\n";
        } catch (Throwable $e) {
            echo "$fn $label: ", get_class($e), ": ", $e->getMessage(), "\n";
        }
    }
}
--EXPECTF--
deflate_init object member: deflate_init object member: Error: Object of class stdClass could not be converted to string
deflate_init array member: 
Warning: Array to string conversion in %s on line 21
DeflateContext
deflate_init scalar members: DeflateContext
deflate_init Stringable member: DeflateContext
deflate_init int dictionary: deflate_init int dictionary: TypeError: deflate_init(): Argument #2 ($options) must be of type zero-terminated string or array, int given
deflate_init null dictionary: deflate_init null dictionary: TypeError: deflate_init(): Argument #2 ($options) must be of type zero-terminated string or array, null given
deflate_init object dictionary: deflate_init object dictionary: TypeError: deflate_init(): Argument #2 ($options) must be of type zero-terminated string or array, Word given
deflate_init unknown keys: DeflateContext
inflate_init object member: inflate_init object member: Error: Object of class stdClass could not be converted to string
inflate_init array member: 
Warning: Array to string conversion in %s on line 21
InflateContext
inflate_init scalar members: InflateContext
inflate_init Stringable member: InflateContext
inflate_init int dictionary: inflate_init int dictionary: TypeError: inflate_init(): Argument #2 ($options) must be of type zero-terminated string or array, int given
inflate_init null dictionary: inflate_init null dictionary: TypeError: inflate_init(): Argument #2 ($options) must be of type zero-terminated string or array, null given
inflate_init object dictionary: inflate_init object dictionary: TypeError: inflate_init(): Argument #2 ($options) must be of type zero-terminated string or array, Word given
inflate_init unknown keys: InflateContext
