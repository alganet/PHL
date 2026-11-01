--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A computed class constant name of class answers the class name
--FILE--
<?php
namespace App;
class Base {
    function names(): array {
        $key = 'Class';
        return [self::{$key}, static::{$key}, $this::{$key}];
    }
}
class Child extends Base {
    function parentName(): string { return parent::{strtoupper('class')}; }
}
var_dump((new Child)->names());
var_dump((new Child)->parentName());
$key = 'class';
var_dump(Child::{$key});
$object = new Child;
var_dump($object::{strtolower('CLASS')});
--EXPECT--
array(3) {
  [0]=>
  string(8) "App\Base"
  [1]=>
  string(9) "App\Child"
  [2]=>
  string(9) "App\Child"
}
string(8) "App\Base"
string(9) "App\Child"
string(9) "App\Child"
