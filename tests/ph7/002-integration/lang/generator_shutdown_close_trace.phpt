--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A generator closed by the shutdown pass is resumed from [internal function]
--INI--
zend.exception_ignore_args=0
zend.exception_string_param_max_len=15
--FILE--
<?php
function gen($tag) { try { yield; } finally { echo $tag, ': ', (new Exception)->getTraceAsString(), "\n"; } }
class H { public $g; function __construct($tag) { $this->g = gen($tag); $this->g->rewind(); }
  function __destruct() {
    $this->g = null;
  } }
$early = gen('unset');
$early->rewind();
unset($early);
$late = gen('shutdown');
$late->rewind();
$h = new H('in destructor');
echo "end\n";
--EXPECTF--
unset: #0 %s(9): gen('unset')
#1 {main}
end
in destructor: #0 %s(5): gen('in destructor')
#1 [internal function]: H->__destruct()
#2 {main}
shutdown: #0 [internal function]: gen('shutdown')
#1 {main}
