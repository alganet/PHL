--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Uri\Rfc3986\Uri resolves against a base, compares normalized, and round-trips through serialize()
--FILE--
<?php
use Uri\Rfc3986\Uri;
use Uri\UriComparisonMode;

$base = new Uri("http://h/a/b/c?x#y");
foreach (['g', './g', 'g/', '/g', '//g', '?z', '#s', 'g?z#s', '..', '../g', '../../../g', '.', ''] as $ref) {
    echo $ref === '' ? "''" : $ref, " => ", $base->resolve($ref)->toRawString(), "\n";
}
var_dump((new Uri("../c?x", new Uri("http://h/a/b/")))->toString());
foreach (['resolve' => fn () => (new Uri("rel"))->resolve("x"), 'construct' => fn () => new Uri("x", new Uri("rel"))] as $what => $fn) {
    try {
        $fn();
    } catch (\Uri\InvalidUriException $e) {
        echo $what, ": ", $e->getMessage(), "\n";
    }
}

$a = new Uri("HTTPS://user:pw@EX.com:8080/a/../b?q#f");
$b = new Uri("https://user:pw@ex.com:8080/b?q#g");
var_dump($a->equals($b), $a->equals($b, UriComparisonMode::IncludeFragment), $a->equals($a, UriComparisonMode::IncludeFragment));
var_dump($a == $b, $a == new Uri("other"), $a === clone $a);

$c = clone $a;
var_dump($c->toRawString(), $c->withPath('/z')->toRawString(), $c->toRawString());

$s = serialize($a);
echo $s, "\n";
$back = unserialize($s);
var_dump($back->toRawString(), $back->getHost());
var_dump($a->__serialize());
var_dump($a);
print_r(new Uri("x:y"));
echo "\n";
var_export(new Uri("x:y"));
echo "\n";
var_dump((array) $a, json_encode($a));

foreach (['O:15:"Uri\Rfc3986\Uri":2:{i:0;a:1:{s:3:"uri";s:3:"a b";}i:1;a:0:{}}',
          'O:15:"Uri\Rfc3986\Uri":1:{i:0;a:1:{s:3:"uri";s:3:"abc";}}',
          'O:15:"Uri\Rfc3986\Uri":2:{i:0;a:1:{s:3:"uri";s:3:"abc";}i:1;a:1:{s:1:"p";i:1;}}'] as $bad) {
    try {
        unserialize($bad);
    } catch (Exception $e) {
        echo get_class($e), ": ", $e->getMessage(), "\n";
    }
}
try {
    $a->__unserialize([['uri' => 'x'], []]);
} catch (Exception $e) {
    echo get_class($e), ": ", $e->getMessage(), " / ", get_class($e->getPrevious()), ": ", $e->getPrevious()->getMessage(), "\n";
}
try {
    $a->__construct("y");
} catch (Error $e) {
    echo get_class($e), ": ", $e->getMessage(), "\n";
}
--EXPECTF--
g => http://h/a/b/g
./g => http://h/a/b/g
g/ => http://h/a/b/g/
/g => http://h/g
//g => http://g
?z => http://h/a/b/c?z
#s => http://h/a/b/c?x#s
g?z#s => http://h/a/b/g?z#s
.. => http://h/a/
../g => http://h/a/g
../../../g => http://h/g
. => http://h/a/b/
'' => http://h/a/b/c?x
string(14) "http://h/a/c?x"
resolve: The specified base URI must be absolute
construct: The specified base URI must be absolute
bool(true)
bool(false)
bool(true)
bool(true)
bool(true)
bool(false)
string(38) "HTTPS://user:pw@EX.com:8080/a/../b?q#f"
string(33) "HTTPS://user:pw@EX.com:8080/z?q#f"
string(38) "HTTPS://user:pw@EX.com:8080/a/../b?q#f"
O:15:"Uri\Rfc3986\Uri":2:{i:0;a:1:{s:3:"uri";s:38:"HTTPS://user:pw@EX.com:8080/a/../b?q#f";}i:1;a:0:{}}
string(38) "HTTPS://user:pw@EX.com:8080/a/../b?q#f"
string(6) "ex.com"
array(2) {
  [0]=>
  array(1) {
    ["uri"]=>
    string(38) "HTTPS://user:pw@EX.com:8080/a/../b?q#f"
  }
  [1]=>
  array(0) {
  }
}
object(Uri\Rfc3986\Uri)#%d (8) {
  ["scheme"]=>
  string(5) "HTTPS"
  ["username"]=>
  string(4) "user"
  ["password"]=>
  string(2) "pw"
  ["host"]=>
  string(6) "EX.com"
  ["port"]=>
  int(8080)
  ["path"]=>
  string(7) "/a/../b"
  ["query"]=>
  string(1) "q"
  ["fragment"]=>
  string(1) "f"
}
Uri\Rfc3986\Uri Object
(
    [scheme] => x
    [username] => 
    [password] => 
    [host] => 
    [port] => 
    [path] => y
    [query] => 
    [fragment] => 
)

\Uri\Rfc3986\Uri::__set_state(array(
))
array(0) {
}
string(2) "{}"
Exception: Invalid serialization data for Uri\Rfc3986\Uri object
Exception: Invalid serialization data for Uri\Rfc3986\Uri object
Exception: Invalid serialization data for Uri\Rfc3986\Uri object
Exception: Invalid serialization data for Uri\Rfc3986\Uri object / Error: Cannot modify readonly object of class Uri\Rfc3986\Uri
Error: Cannot modify readonly object of class Uri\Rfc3986\Uri
