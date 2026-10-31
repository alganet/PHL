--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
stream_wrapper_register() takes a resource number
--FILE--
<?php
/* php registers a userland wrapper as a resource ("stream factory") before it
 * checks the protocol, so every stream_wrapper_register() call takes a
 * resource number -- one refused as a duplicate as well
 * -- and the resources made after it are numbered one further on. */
class W {
  public $context;
  function stream_open($p, $m, $o, &$op) { echo "  context: "; var_dump($this->context); return true; }
}
var_dump(stream_context_create());
var_dump(stream_wrapper_register('ww', 'W'));
var_dump(fopen('php://memory', 'r'));
var_dump(fopen('ww://x', 'r'));
var_dump(@stream_wrapper_register('ww', 'W'));
var_dump(@stream_wrapper_register('ww', 'W'));
var_dump(stream_register_wrapper('w2', 'W'));
var_dump(stream_wrapper_unregister('w2'));
var_dump(stream_context_create());
var_dump(fopen('ww://y', 'r'));
--EXPECT--
resource(4) of type (stream-context)
bool(true)
resource(7) of type (stream)
  context: resource(6) of type (stream-context)
resource(8) of type (stream)
bool(false)
bool(false)
bool(true)
bool(true)
resource(12) of type (stream-context)
  context: resource(6) of type (stream-context)
resource(13) of type (stream)
