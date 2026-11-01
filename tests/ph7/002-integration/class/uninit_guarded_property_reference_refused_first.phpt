--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reference to an uninitialized readonly or private(set) property is refused before it is read
--FILE--
<?php
class Config {
    public readonly int $port;
    public readonly ?string $host;
    public private(set) int $retries;
    public private(set) ?int $timeout;
    function __construct() {
        try { $r = &$this->port; echo "bound port\n"; } catch (Error $e) { echo $e->getMessage(), "\n"; }
        try { $r = &$this->host; echo "bound host\n"; } catch (Error $e) { echo $e->getMessage(), "\n"; }
        try { $r = &$this->timeout; echo "bound timeout\n"; } catch (Error $e) { echo $e->getMessage(), "\n"; }
    }
}
function fill(&$slot) {}
$c = new Config;
try { $r = &$c->retries; echo "bound retries\n"; } catch (Error $e) { echo $e->getMessage(), "\n"; }
try { fill($c->retries); } catch (Error $e) { echo $e->getMessage(), "\n"; }
try { fill($c->port); } catch (Error $e) { echo $e->getMessage(), "\n"; }
$blank = (new ReflectionClass(Config::class))->newInstanceWithoutConstructor();
try { $r = &$blank->host; } catch (Error $e) { echo $e->getMessage(), "\n"; }
try { $r = &$blank->timeout; } catch (Error $e) { echo $e->getMessage(), "\n"; }
var_dump($c, $blank);
--EXPECT--
Cannot indirectly modify readonly property Config::$port
Cannot indirectly modify readonly property Config::$host
bound timeout
Cannot indirectly modify private(set) property Config::$retries from global scope
Cannot indirectly modify private(set) property Config::$retries from global scope
Cannot indirectly modify readonly property Config::$port
Cannot indirectly modify readonly property Config::$host
Cannot indirectly modify private(set) property Config::$timeout from global scope
object(Config)#1 (1) {
  ["port"]=>
  uninitialized(int)
  ["host"]=>
  uninitialized(?string)
  ["retries"]=>
  uninitialized(int)
  ["timeout"]=>
  NULL
}
object(Config)#4 (0) {
  ["port"]=>
  uninitialized(int)
  ["host"]=>
  uninitialized(?string)
  ["retries"]=>
  uninitialized(int)
  ["timeout"]=>
  uninitialized(?int)
}
