--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Invoking a static method through a subclass's reflector binds static to that subclass
--FILE--
<?php
abstract class Model {
    const TABLE = 'models';
    public static function table(string $suffix = '') { return static::TABLE . $suffix . ' via ' . static::class; }
    protected static function hidden() { return static::class; }
}
class User extends Model { const TABLE = 'users'; }

foreach (['User::table', 'Model::table'] as $name) {
    $m = ReflectionMethod::createFromMethodName($name);
    echo $name, ': ', $m->invoke(null), ' | ', $m->invokeArgs(null, ['!']), "\n";
}
echo (new ReflectionMethod('User', 'table'))->invoke(null, '?'), "\n";
echo (new ReflectionMethod(new User, 'table'))->invokeArgs(null, ['suffix' => '#']), "\n";
echo (new ReflectionMethod('User', 'hidden'))->invoke(null), "\n";
// the declaring class is still what `class` reports
echo (new ReflectionMethod('User', 'table'))->class, "\n";
?>
--EXPECT--
User::table: users via User | users! via User
Model::table: models via Model | models! via Model
users? via User
users# via User
User
Model
