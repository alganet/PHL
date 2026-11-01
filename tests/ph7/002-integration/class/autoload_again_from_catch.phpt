--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class an autoloader failed for is asked for again from the catch that took its exception
--FILE--
<?php
$n = 0;
spl_autoload_register(function ($name) use (&$n) {
    $n++;
    echo "load $name ($n)\n";
    var_dump(class_exists($name), class_exists(strtoupper($name)));
    if ($n < 3) { try { new $name; } catch (Error $e) { echo "inner: ", $e->getMessage(), "\n"; } }
    throw new Exception("from $name");
});
try { new Zed; } catch (Exception $e) {
    echo "caught ", $e->getMessage(), "\n";
    try { echo Zed::K; } catch (Exception $e) { echo "again ", $e->getMessage(), "\n"; }
}
echo "n=$n\n";

--EXPECT--
load Zed (1)
bool(false)
bool(false)
inner: Class "Zed" not found
caught from Zed
load Zed (2)
bool(false)
bool(false)
inner: Class "Zed" not found
again from Zed
n=2
