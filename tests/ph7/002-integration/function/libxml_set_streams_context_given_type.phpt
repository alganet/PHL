--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
libxml_set_streams_context() names the type it was given the way php does
--FILE--
<?php
foreach ([new stdClass, new ArrayIterator([]), fn() => 1, [], 'ctx', 7, 0.5, true, false, null] as $value) {
    try {
        libxml_set_streams_context($value);
    } catch (TypeError $e) {
        echo $e->getMessage(), "\n";
    }
}
libxml_set_streams_context(stream_context_create());
echo "a real context is taken\n";
?>
--EXPECT--
libxml_set_streams_context(): Argument #1 ($context) must be of type resource, stdClass given
libxml_set_streams_context(): Argument #1 ($context) must be of type resource, ArrayIterator given
libxml_set_streams_context(): Argument #1 ($context) must be of type resource, Closure given
libxml_set_streams_context(): Argument #1 ($context) must be of type resource, array given
libxml_set_streams_context(): Argument #1 ($context) must be of type resource, string given
libxml_set_streams_context(): Argument #1 ($context) must be of type resource, int given
libxml_set_streams_context(): Argument #1 ($context) must be of type resource, float given
libxml_set_streams_context(): Argument #1 ($context) must be of type resource, true given
libxml_set_streams_context(): Argument #1 ($context) must be of type resource, false given
libxml_set_streams_context(): Argument #1 ($context) must be of type resource, null given
a real context is taken
