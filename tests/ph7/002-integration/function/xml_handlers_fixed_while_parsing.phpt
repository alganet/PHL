--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
No xml handler may change while the parser is running one
--FILE--
<?php
// No handler may change while the parser is running one.
$running = xml_parser_create();
xml_set_element_handler($running, function ($p, $name) use ($running) {
    foreach (['element' => fn() => xml_set_element_handler($running, null, null),
              'character data' => fn() => xml_set_character_data_handler($running, null)] as $what => $f) {
        try {
            $f();
        } catch (Error $e) {
            echo "$what inside $name: ", $e->getMessage(), "\n";
        }
    }
}, null);
xml_parse($running, '<root/>', true);
--EXPECT--
element inside ROOT: Cannot change handlers while parsing
character data inside ROOT: Cannot change handlers while parsing
