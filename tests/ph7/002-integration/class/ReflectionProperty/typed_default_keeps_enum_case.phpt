--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A typed property default naming an enum case keeps the case, not its backing value
--DESCRIPTION--
An enum case is a class constant whose value is an object, so php's compiler
never substitutes it into a property default: a backed case's int or string
is not the default, and the enum-typed property accepts it. A constant that
aliases a case stays a name too; a plain int constant on the enum still folds.
--FILE--
<?php
enum Level: int { case Debug = 100; case Info = 200; const ALIAS = self::Info; const N = 5; }
enum Mode: string { case Full = 'FULL'; }
enum Plain { case A; }
abstract class Handler {
    protected Level $level = Level::Debug;
    protected Level $alias = Level::ALIAS;
    protected int $n = Level::N;
    protected Mode $mode = Mode::Full;
    protected ?Plain $p = Plain::A;
    protected Plain|int $u = Plain::A;
}
class Concrete extends Handler {
    function all() { return [$this->level, $this->alias, $this->n, $this->mode, $this->p, $this->u]; }
}
var_dump((new Concrete)->all());
foreach (['level', 'alias', 'mode', 'p'] as $name) {
    var_dump((new ReflectionProperty('Handler', $name))->getDefaultValue());
}

--EXPECT--
array(6) {
  [0]=>
  enum(Level::Debug)
  [1]=>
  enum(Level::Info)
  [2]=>
  int(5)
  [3]=>
  enum(Mode::Full)
  [4]=>
  enum(Plain::A)
  [5]=>
  enum(Plain::A)
}
enum(Level::Debug)
enum(Level::Info)
enum(Mode::Full)
enum(Plain::A)
