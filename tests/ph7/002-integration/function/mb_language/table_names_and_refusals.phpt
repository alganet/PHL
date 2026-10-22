--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_language() reads and writes mbstring.language by libmbfl's table, and a refused name resets it to neutral
--DESCRIPTION--
php resolves a language by its name across the whole table, then its short
name, then its aliases ("Deutsch", "universal"), ignoring case, and answers
the table name. Setting goes through the directive: a name the table does not
know is a ValueError. php's update handler resets the language to neutral
before it refuses, while the directive keeps its string, so mb_language() and
ini_get() then disagree. ini_set() refuses the same names quietly.
--FILE--
<?php
var_dump(mb_language(), mb_language("ja"), mb_language(), ini_get("mbstring.language"));
var_dump(mb_language("uni"), mb_language(), mb_language("en"), mb_language());
var_dump(mb_language("Deutsch"), mb_language(), ini_get("mbstring.language"));
var_dump(mb_language("UNIVERSAL"), mb_language(), mb_language(null));
var_dump(mb_language("zh-TW"), mb_language(), mb_language("Simplified chinese"), mb_language());
foreach (["xx", "", "ja "] as $bad) {
    try {
        mb_language($bad);
    } catch (Throwable $e) {
        echo get_class($e), ": ", $e->getMessage(), "\n";
    }
}
try {
    mb_language([]);
} catch (Throwable $e) {
    echo get_class($e), ": ", $e->getMessage(), "\n";
}
// The refusals left the language neutral and the directive as it was.
var_dump(mb_language(), ini_get("mbstring.language"));
var_dump(ini_set("mbstring.language", "xx"), ini_set("mbstring.language", "Deutsch"), mb_language());
ini_restore("mbstring.language");
var_dump(mb_language());
echo new ReflectionFunction("mb_language"), (new ReflectionFunction("mb_language"))->getExtensionName(), "\n";
echo get_extension_funcs("mbstring")[0], "\n";
?>
--EXPECT--
string(7) "neutral"
bool(true)
string(8) "Japanese"
string(2) "ja"
bool(true)
string(3) "uni"
bool(true)
string(7) "English"
bool(true)
string(6) "German"
string(7) "Deutsch"
bool(true)
string(3) "uni"
string(3) "uni"
bool(true)
string(19) "Traditional Chinese"
bool(true)
string(18) "Simplified Chinese"
ValueError: mb_language(): Argument #1 ($language) must be a valid language, "xx" given
ValueError: mb_language(): Argument #1 ($language) must be a valid language, "" given
ValueError: mb_language(): Argument #1 ($language) must be a valid language, "ja " given
TypeError: mb_language(): Argument #1 ($language) must be of type ?string, array given
string(7) "neutral"
string(18) "Simplified chinese"
bool(false)
string(18) "Simplified chinese"
string(6) "German"
string(7) "neutral"
Function [ <internal:mbstring> function mb_language ] {

  - Parameters [1] {
    Parameter #0 [ <optional> ?string $language = null ]
  }
  - Return [ string|bool ]
}
mbstring
mb_language
