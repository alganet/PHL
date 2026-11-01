--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A deprecated __call or __callStatic is named by the method that was called
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class Gateway {
    #[\Deprecated("use send()")]
    public function __call(string $name, array $args) { return helper($name); }
    #[\Deprecated(since: "2.0")]
    public static function __callStatic(string $name, array $args) { return $name; }
}
#[\Deprecated]
function helper($x) { return $x; }
$g = new Gateway;
echo $g->fetch(), "\n";
echo Gateway::build(), "\n";
echo [$g, 'viaArray'](), "\n";
echo call_user_func(['Gateway', 'viaCuf']), "\n";
echo $g->__call('direct', []), "\n";
--EXPECTF--

Deprecated: Method Gateway::fetch() is deprecated, use send() in %s on line 11

Deprecated: Function helper() is deprecated in %s on line 4
fetch

Deprecated: Method Gateway::build() is deprecated since 2.0 in %s on line 12
build

Deprecated: Method Gateway::viaArray() is deprecated, use send() in %s on line 13

Deprecated: Function helper() is deprecated in %s on line 4
viaArray

Deprecated: Method Gateway::viaCuf() is deprecated since 2.0 in %s on line 14
viaCuf

Deprecated: Method Gateway::__call() is deprecated, use send() in %s on line 15

Deprecated: Function helper() is deprecated in %s on line 4
direct
