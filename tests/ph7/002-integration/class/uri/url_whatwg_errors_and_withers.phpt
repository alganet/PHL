--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Uri\WhatWg\Url reports validation errors, and its withers follow the URL API setters
--FILE--
<?php
use Uri\WhatWg\Url;
use Uri\WhatWg\InvalidUrlException;
use Uri\WhatWg\UrlValidationError;
use Uri\WhatWg\UrlValidationErrorType;

function show(array $errors) {
    foreach ($errors as $e) {
        echo "  ", $e->type->name, $e->failure ? " (failure)" : "", " at ", json_encode($e->context), "\n";
    }
}
foreach ([" http://u:p@h\\a b\t/ ", 'http://0x1.2.300.4./', 'https:h', 'http://[1::2::3]/', "http://x/\xff%zz"] as $s) {
    echo json_encode($s), " => ", Url::parse($s, null, $errors)?->toAsciiString() ?? 'NULL', "\n";
    show($errors);
}
try {
    new Url("http://[::1", null, $soft);
} catch (InvalidUrlException $e) {
    echo get_class($e), ": ", $e->getMessage(), "\n";
    show($e->errors);
    var_dump($soft);
}
$u = new Url(" https://u:p@h.com:8080/p/q?x#f", null, $soft);
show($soft);
foreach ([['withScheme', 'HTTP'], ['withScheme', 'foo'], ['withScheme', '1x'], ['withUsername', 'a b@'],
          ['withUsername', null], ['withPassword', "\u{e9}"], ['withHost', 'EX.com'], ['withHost', 'a b'],
          ['withHost', null], ['withPort', 443], ['withPort', null], ['withPort', 70000], ['withPath', 'x y/z'],
          ['withQuery', '?a b#'], ['withQuery', ''], ['withFragment', '#c d'], ['withFragment', null]] as [$m, $v]) {
    try {
        echo $m, "(", var_export($v, true), ") => ", $u->$m($v)->toAsciiString(), "\n";
    } catch (InvalidUrlException $e) {
        echo $m, "(", var_export($v, true), ") ", $e->getMessage(), "\n";
        show($e->errors);
    }
}
var_dump($u->equals(new Url("HTTPS://u:p@H.com:8080/p/../p/q?x#g")), $u->equals(new Url("https://u:p@h.com:8080/p/q?x#g"), Uri\UriComparisonMode::IncludeFragment));
var_dump($u->resolve("../z", $soft2)->toAsciiString(), $soft2);
$e = new InvalidUrlException("m", [new UrlValidationError("ctx", UrlValidationErrorType::HostMissing, true)], 7);
var_dump($e->getMessage(), $e->getCode(), $e->errors[0]->type, (new InvalidUrlException())->errors);
try {
    new InvalidUrlException("m", ["not an error"]);
} catch (ValueError $e) {
    echo get_class($e), ": ", $e->getMessage(), "\n";
}
echo serialize($u), "\n", unserialize(serialize($u))->toAsciiString(), "\n";
var_dump($u->__debugInfo());
--EXPECT--
" http:\/\/u:p@h\\a b\t\/ " => http://u:p@h/a%20b/
  InvalidUrlUnit at " b\/"
  InvalidReverseSoldius at "\\a b\/"
  InvalidCredentials at "@h\\a b\/"
  InvalidUrlUnit at "\t\/ "
  InvalidUrlUnit at " "
  InvalidUrlUnit at " http:\/\/u:p@h\\a b\t\/ "
"http:\/\/0x1.2.300.4.\/" => NULL
  Ipv4EmptyPart at ""
  Ipv4OutOfRangePart (failure) at "300.4."
  Ipv4NonDecimalPart at "0x1.2.300.4."
"https:h" => https://h/
  SpecialSchemeMissingFollowingSolidus at "h"
"http:\/\/[1::2::3]\/" => NULL
  Ipv6MultipleCompression (failure) at ":3]\/"
 => http://x/%FF%zz
  InvalidUrlUnit at "%zz"
  InvalidUrlUnit at 
Uri\WhatWg\InvalidUrlException: The specified URI is malformed (Ipv6Unclosed)
  Ipv6Unclosed (failure) at "1"
NULL
  InvalidCredentials at "@h.com:8080\/p\/q?x#f"
  InvalidUrlUnit at " https:\/\/u:p@h.com:8080\/p\/q?x#f"
withScheme('HTTP') => http://u:p@h.com:8080/p/q?x#f
withScheme('foo') => https://u:p@h.com:8080/p/q?x#f
withScheme('1x') => withScheme('1x') The specified scheme is malformed
withUsername('a b@') => https://a%20b%40:p@h.com:8080/p/q?x#f
withUsername(NULL) => https://:p@h.com:8080/p/q?x#f
withPassword('é') => https://u:%C3%A9@h.com:8080/p/q?x#f
withHost('EX.com') => https://u:p@ex.com:8080/p/q?x#f
withHost('a b') => withHost('a b') The specified host is malformed (DomainInvalidCodePoint)
  DomainInvalidCodePoint (failure) at " b"
withHost(NULL) => withHost(NULL) The specified host is malformed (HostMissing)
  HostMissing (failure) at ""
withPort(443) => https://u:p@h.com/p/q?x#f
withPort(NULL) => https://u:p@h.com/p/q?x#f
withPort(70000) => withPort(70000) The specified port is malformed (PortOutOfRange)
  PortOutOfRange (failure) at ""
withPath('x y/z') => https://u:p@h.com:8080/x%20y/z?x#f
withQuery('?a b#') => https://u:p@h.com:8080/p/q?a%20b%23#f
withQuery('') => https://u:p@h.com:8080/p/q#f
withFragment('#c d') => https://u:p@h.com:8080/p/q?x#c%20d
withFragment(NULL) => https://u:p@h.com:8080/p/q?x
bool(true)
bool(false)
string(24) "https://u:p@h.com:8080/z"
array(0) {
}
string(1) "m"
int(7)
enum(Uri\WhatWg\UrlValidationErrorType::HostMissing)
array(0) {
}
ValueError: Uri\WhatWg\InvalidUrlException::__construct(): Argument #2 ($errors) must be a list of Uri\WhatWg\UrlValidationError
O:14:"Uri\WhatWg\Url":2:{i:0;a:1:{s:3:"uri";s:30:"https://u:p@h.com:8080/p/q?x#f";}i:1;a:0:{}}
https://u:p@h.com:8080/p/q?x#f
array(8) {
  ["scheme"]=>
  string(5) "https"
  ["username"]=>
  string(1) "u"
  ["password"]=>
  string(1) "p"
  ["host"]=>
  string(5) "h.com"
  ["port"]=>
  int(8080)
  ["path"]=>
  string(4) "/p/q"
  ["query"]=>
  string(1) "x"
  ["fragment"]=>
  string(1) "f"
}
