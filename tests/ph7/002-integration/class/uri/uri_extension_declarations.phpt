--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The uri extension declares its classes, enum and exceptions the way php's does
--FILE--
<?php
var_dump(extension_loaded('uri'));
echo implode(", ", (new ReflectionExtension('uri'))->getClassNames()), "\n";
foreach (['Uri\UriException', 'Uri\UriError', 'Uri\InvalidUriException', 'Uri\WhatWg\InvalidUrlException'] as $c) {
    echo $c, " extends ", get_parent_class($c), "\n";
}
var_dump(Uri\UriComparisonMode::cases());
echo implode(", ", array_map(fn ($c) => $c->name, Uri\WhatWg\UrlValidationErrorType::cases())), "\n";
foreach (['Uri\WhatWg\Url', 'Uri\WhatWg\UrlValidationError'] as $c) {
    $rc = new ReflectionClass($c);
    echo $c, ": final ", var_export($rc->isFinal(), true), ", readonly ", var_export($rc->isReadOnly(), true), ", ", count($rc->getMethods()), " methods\n";
}
$r = new ReflectionClass(Uri\Rfc3986\Uri::class);
var_dump($r->isFinal(), $r->isReadOnly(), $r->isInternal(), $r->getExtensionName(), count($r->getMethods()), $r->getProperties());
echo $r->getMethod('equals'), $r->getMethod('parse');
try {
    $r->newInstanceWithoutConstructor();
} catch (ReflectionException $e) {
    echo $e->getMessage(), "\n";
}
try {
    $o = new Uri\Rfc3986\Uri("x");
    $o->dyn = 1;
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
--EXPECT--
bool(true)
Uri\Rfc3986\Uri, Uri\WhatWg\Url, Uri\UriComparisonMode, Uri\UriException, Uri\UriError, Uri\InvalidUriException, Uri\WhatWg\InvalidUrlException, Uri\WhatWg\UrlValidationError, Uri\WhatWg\UrlValidationErrorType
Uri\UriException extends Exception
Uri\UriError extends Error
Uri\InvalidUriException extends Uri\UriException
Uri\WhatWg\InvalidUrlException extends Uri\InvalidUriException
array(2) {
  [0]=>
  enum(Uri\UriComparisonMode::IncludeFragment)
  [1]=>
  enum(Uri\UriComparisonMode::ExcludeFragment)
}
DomainToAscii, DomainToUnicode, DomainInvalidCodePoint, HostInvalidCodePoint, Ipv4EmptyPart, Ipv4TooManyParts, Ipv4NonNumericPart, Ipv4NonDecimalPart, Ipv4OutOfRangePart, Ipv6Unclosed, Ipv6InvalidCompression, Ipv6TooManyPieces, Ipv6MultipleCompression, Ipv6InvalidCodePoint, Ipv6TooFewPieces, Ipv4InIpv6TooManyPieces, Ipv4InIpv6InvalidCodePoint, Ipv4InIpv6OutOfRangePart, Ipv4InIpv6TooFewParts, InvalidUrlUnit, SpecialSchemeMissingFollowingSolidus, MissingSchemeNonRelativeUrl, InvalidReverseSoldius, InvalidCredentials, HostMissing, PortOutOfRange, PortInvalid, FileInvalidWindowsDriveLetter, FileInvalidWindowsDriveLetterHost
Uri\WhatWg\Url: final true, readonly true, 26 methods
Uri\WhatWg\UrlValidationError: final true, readonly true, 1 methods
bool(true)
bool(true)
bool(true)
string(3) "uri"
int(33)
array(0) {
}
Method [ <internal:uri> public method equals ] {

  - Parameters [2] {
    Parameter #0 [ <required> Uri\Rfc3986\Uri $uri ]
    Parameter #1 [ <optional> Uri\UriComparisonMode $comparisonMode = Uri\UriComparisonMode::ExcludeFragment ]
  }
  - Return [ bool ]
}
Method [ <internal:uri> static public method parse ] {

  - Parameters [2] {
    Parameter #0 [ <required> string $uri ]
    Parameter #1 [ <optional> ?Uri\Rfc3986\Uri $baseUrl = null ]
  }
  - Return [ ?static ]
}
Class Uri\Rfc3986\Uri is an internal class marked as final that cannot be instantiated without invoking its constructor
Cannot create dynamic property Uri\Rfc3986\Uri::$dyn
