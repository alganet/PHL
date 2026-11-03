--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Constructing a UrlValidationError or an InvalidUrlException again is refused at the first readonly property set
--FILE--
<?php
use Uri\WhatWg\InvalidUrlException;
use Uri\WhatWg\UrlValidationError;
use Uri\WhatWg\UrlValidationErrorType;

$error = new UrlValidationError('first', UrlValidationErrorType::HostMissing, true);
try {
    $error->__construct('second', UrlValidationErrorType::PortInvalid, false);
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
var_dump($error->context, $error->type->name, $error->failure);

$exception = new InvalidUrlException('first', [$error], 3, new Exception('cause'));
foreach ([['second'], ['third', []], ['fourth', [], 9, null]] as $args) {
    try {
        $exception->__construct(...$args);
    } catch (Error $e) {
        echo $e->getMessage(), "\n";
    }
}
var_dump($exception->getMessage(), $exception->getCode(), count($exception->errors), $exception->getPrevious()?->getMessage());
--EXPECT--
Cannot modify readonly property Uri\WhatWg\UrlValidationError::$context
string(5) "first"
string(11) "HostMissing"
bool(true)
Cannot modify readonly property Uri\WhatWg\InvalidUrlException::$errors
Cannot modify readonly property Uri\WhatWg\InvalidUrlException::$errors
Cannot modify readonly property Uri\WhatWg\InvalidUrlException::$errors
string(6) "fourth"
int(9)
int(1)
string(5) "cause"
