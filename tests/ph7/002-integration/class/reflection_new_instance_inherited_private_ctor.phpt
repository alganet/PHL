--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ReflectionClass::newInstance() reports an inherited private constructor as new would
--FILE--
<?php
class Vault { private function __construct() {} }
class Safe extends Vault {}
class Locker { protected function __construct() {} }
class Box extends Locker {}
trait Sealed { private function __construct() {} }
class Crate { use Sealed; }
class Pallet extends Crate {}

foreach (['Vault', 'Safe', 'Locker', 'Box', 'Crate', 'Pallet'] as $class) {
    $rc = new ReflectionClass($class);
    foreach (['newInstance' => [], 'newInstanceArgs' => [[]]] as $method => $args) {
        try {
            $rc->$method(...$args);
            echo "$class::$method: made\n";
        } catch (Throwable $e) {
            echo "$class::$method: ", get_class($e), ': ', $e->getMessage(), "\n";
        }
    }
}
?>
--EXPECT--
Vault::newInstance: ReflectionException: Access to non-public constructor of class Vault
Vault::newInstanceArgs: ReflectionException: Access to non-public constructor of class Vault
Safe::newInstance: Error: Call to private Vault::__construct() from scope Safe
Safe::newInstanceArgs: Error: Call to private Vault::__construct() from scope Safe
Locker::newInstance: ReflectionException: Access to non-public constructor of class Locker
Locker::newInstanceArgs: ReflectionException: Access to non-public constructor of class Locker
Box::newInstance: ReflectionException: Access to non-public constructor of class Box
Box::newInstanceArgs: ReflectionException: Access to non-public constructor of class Box
Crate::newInstance: ReflectionException: Access to non-public constructor of class Crate
Crate::newInstanceArgs: ReflectionException: Access to non-public constructor of class Crate
Pallet::newInstance: Error: Call to private Crate::__construct() from scope Pallet
Pallet::newInstanceArgs: Error: Call to private Crate::__construct() from scope Pallet
