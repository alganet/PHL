--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An XMLParser's libxml context, document and handlers go with the object, so making and dropping parsers does not grow memory, and the handlers still receive their parser
--EXTENSIONS--
xml
--FILE--
<?php
/* A parser goes with its object: making and dropping parsers does not grow memory. */
function flat($fn) {
    for ($i = 0; $i < 300; $i++) { $fn(); }
    $m = memory_get_usage();
    for ($i = 0; $i < 3000; $i++) { $fn(); }
    return memory_get_usage() - $m > 32768 ? 'grows' : 'flat';
}
echo 'plain parse: ', flat(function () { $p = xml_parser_create(); xml_parse($p, '<a><b>t</b></a>', true); }), "\n";
echo 'into_struct: ', flat(function () { $p = xml_parser_create(); xml_parse_into_struct($p, '<a x="1"><b/></a>', $v, $ix); }), "\n";
echo 'with handlers: ', flat(function () {
    $p = xml_parser_create_ns();
    xml_set_element_handler($p, function ($p, $n, $a) {}, function ($p, $n) {});
    xml_set_character_data_handler($p, function ($p, $d) {});
    xml_parse($p, '<a xmlns="u">t</a>', true);
}), "\n";
/* and the handlers still see their parser */
$seen = [];
$p = xml_parser_create();
xml_set_element_handler($p, function ($parser, $name) use (&$seen) { $seen[] = $name . ':' . get_class($parser); }, null);
xml_parse($p, '<root><child/></root>', true);
echo implode(' ', $seen), "\n";
unset($p);
echo xml_error_string(4), "\n";
--EXPECT--
plain parse: flat
into_struct: flat
with handlers: flat
ROOT:XMLParser CHILD:XMLParser
Not well-formed (invalid token)
