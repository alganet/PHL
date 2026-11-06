--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
xml_set_*_handler() refuse a non-callable in php's words
--FILE--
<?php
class Sink {
    public function tag($parser, $name, $attrs = []) {}
}
$parser = xml_parser_create();
$ok = [new Sink, 'tag'];
function attempt(string $label, callable $f): void {
    try {
        var_dump($f());
    } catch (TypeError $e) {
        echo "$label: ", $e->getMessage(), "\n";
    }
}
// A handler that is neither null, a string nor a callable is refused in
// php's own words -- with no "given" after them. xml_set_element_handler()
// screens both before storing either, and its last resort names argument #2
// unless the start handler is null or a string, even a callable one.
attempt('[] / callable', fn() => xml_set_element_handler($parser, [], $ok));
attempt('callable / []', fn() => xml_set_element_handler($parser, $ok, []));
attempt('strlen / object', fn() => xml_set_element_handler($parser, 'strlen', new stdClass));
attempt('callable / callable', fn() => xml_set_element_handler($parser, $ok, $ok));
attempt('data []', fn() => xml_set_character_data_handler($parser, []));
attempt('pi object', fn() => xml_set_processing_instruction_handler($parser, new stdClass));
attempt('default closure', fn() => xml_set_default_handler($parser, fn() => null));
--EXPECT--
[] / callable: xml_set_element_handler(): Argument #2 ($start_handler) must be of type callable|string|null
callable / []: xml_set_element_handler(): Argument #2 ($start_handler) must be of type callable|string|null
strlen / object: xml_set_element_handler(): Argument #3 ($end_handler) must be of type callable|string|null
bool(true)
data []: xml_set_character_data_handler(): Argument #2 ($handler) must be of type callable|string|null
pi object: xml_set_processing_instruction_handler(): Argument #2 ($handler) must be of type callable|string|null
bool(true)
