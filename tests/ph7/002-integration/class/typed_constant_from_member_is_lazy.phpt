--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A typed class constant built from another class's member is evaluated on first access
--FILE--
<?php
const DEFAULTS = new stdClass();
enum Phase { case Boot; case Run; }
class Settings {
    public const Phase START = Phase::Boot;
    public const int LIMIT = Phase::Run;
}
var_dump(DEFAULTS);
var_dump(Settings::START);
try {
    var_dump(Settings::LIMIT);
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
--EXPECT--
object(stdClass)#1 (0) {
}
enum(Phase::Boot)
Cannot assign Phase to class constant Settings::LIMIT of type int
