--TEST--
Under strict_types an xml_set_*_handler() refuses a non-string scalar handler with php's own type error
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
declare(strict_types=1);
$p = xml_parser_create();
foreach ([true, 10, 1.5, [1], new stdClass, null] as $h) {
    try { var_dump(xml_set_processing_instruction_handler($p, $h)); } catch (Throwable $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
    try { var_dump(xml_set_element_handler($p, $h, null)); } catch (Throwable $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
    try { var_dump(xml_set_element_handler($p, null, $h)); } catch (Throwable $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
}
--EXPECT--
TypeError: xml_set_processing_instruction_handler(): Argument #2 ($handler) must be of type callable|string|null
TypeError: xml_set_element_handler(): Argument #2 ($start_handler) must be of type callable|string|null
TypeError: xml_set_element_handler(): Argument #3 ($end_handler) must be of type callable|string|null
TypeError: xml_set_processing_instruction_handler(): Argument #2 ($handler) must be of type callable|string|null
TypeError: xml_set_element_handler(): Argument #2 ($start_handler) must be of type callable|string|null
TypeError: xml_set_element_handler(): Argument #3 ($end_handler) must be of type callable|string|null
TypeError: xml_set_processing_instruction_handler(): Argument #2 ($handler) must be of type callable|string|null
TypeError: xml_set_element_handler(): Argument #2 ($start_handler) must be of type callable|string|null
TypeError: xml_set_element_handler(): Argument #3 ($end_handler) must be of type callable|string|null
TypeError: xml_set_processing_instruction_handler(): Argument #2 ($handler) must be of type callable|string|null
TypeError: xml_set_element_handler(): Argument #2 ($start_handler) must be of type callable|string|null
TypeError: xml_set_element_handler(): Argument #3 ($end_handler) must be of type callable|string|null
TypeError: xml_set_processing_instruction_handler(): Argument #2 ($handler) must be of type callable|string|null
TypeError: xml_set_element_handler(): Argument #2 ($start_handler) must be of type callable|string|null
TypeError: xml_set_element_handler(): Argument #3 ($end_handler) must be of type callable|string|null
bool(true)
bool(true)
bool(true)
