--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Uri\Rfc3986\Uri's withers return a changed copy, and refuse what uriparser refuses
--FILE--
<?php
use Uri\Rfc3986\Uri;

$u = new Uri("https://user:pw@ex.com:8080/p?q#f");
$calls = [
    ['withScheme', 'HTTP'], ['withScheme', null], ['withScheme', '1x'], ['withScheme', ''],
    ['withUserInfo', 'a:b%20'], ['withUserInfo', null], ['withUserInfo', 'a b'],
    ['withHost', 'new.host'], ['withHost', '[::1]'], ['withHost', null], ['withHost', ''], ['withHost', '[zz]'],
    ['withPort', 80], ['withPort', null], ['withPort', -1], ['withPort', 0],
    ['withPath', '/x/y'], ['withPath', 'x'], ['withPath', ''], ['withPath', '//x'],
    ['withQuery', 'a=1'], ['withQuery', null], ['withQuery', ''], ['withQuery', 'a#b'],
    ['withFragment', 'z'], ['withFragment', null], ['withFragment', 'a#b'],
];
foreach ($calls as [$method, $arg]) {
    try {
        $r = $u->$method($arg);
        echo $method, "(", var_export($arg, true), ") => ", $r->toRawString(), "\n";
    } catch (\Uri\InvalidUriException $e) {
        echo $method, "(", var_export($arg, true), ") ", get_class($e), ": ", $e->getMessage(), "\n";
    }
}
echo $u->toRawString(), "\n";

$rel = new Uri("/rel");
foreach ([['withUserInfo', 'u'], ['withPort', 1], ['withHost', 'h'], ['withPath', 'x'], ['withPath', '//x']] as [$method, $arg]) {
    try {
        echo "rel ", $method, " => ", $rel->$method($arg)->toRawString(), "\n";
    } catch (\Uri\InvalidUriException $e) {
        echo "rel ", $method, " ", $e->getMessage(), "\n";
    }
}
foreach (["http://u@h:1/", "http://h:1/", "http://h/"] as $s) {
    try {
        echo $s, " without host => ", (new Uri($s))->withHost(null)->toRawString(), "\n";
    } catch (\Uri\InvalidUriException $e) {
        echo $s, " ", $e->getMessage(), "\n";
    }
}
--EXPECT--
withScheme('HTTP') => HTTP://user:pw@ex.com:8080/p?q#f
withScheme(NULL) => //user:pw@ex.com:8080/p?q#f
withScheme('1x') Uri\InvalidUriException: The specified scheme is malformed
withScheme('') Uri\InvalidUriException: The specified scheme is malformed
withUserInfo('a:b%20') => https://a:b%20@ex.com:8080/p?q#f
withUserInfo(NULL) => https://ex.com:8080/p?q#f
withUserInfo('a b') Uri\InvalidUriException: The specified userinfo is malformed
withHost('new.host') => https://user:pw@new.host:8080/p?q#f
withHost('[::1]') => https://user:pw@[0000:0000:0000:0000:0000:0000:0000:0001]:8080/p?q#f
withHost(NULL) Uri\InvalidUriException: Cannot remove the host from a URI that has a userinfo
withHost('') => https://user:pw@:8080/p?q#f
withHost('[zz]') Uri\InvalidUriException: The specified host is malformed
withPort(80) => https://user:pw@ex.com:80/p?q#f
withPort(NULL) => https://user:pw@ex.com/p?q#f
withPort(-1) Uri\InvalidUriException: The specified port is malformed
withPort(0) => https://user:pw@ex.com:0/p?q#f
withPath('/x/y') => https://user:pw@ex.com:8080/x/y?q#f
withPath('x') Uri\InvalidUriException: The specified path is malformed
withPath('') => https://user:pw@ex.com:8080?q#f
withPath('//x') => https://user:pw@ex.com:8080//x?q#f
withQuery('a=1') => https://user:pw@ex.com:8080/p?a=1#f
withQuery(NULL) => https://user:pw@ex.com:8080/p#f
withQuery('') => https://user:pw@ex.com:8080/p?#f
withQuery('a#b') Uri\InvalidUriException: The specified query is malformed
withFragment('z') => https://user:pw@ex.com:8080/p?q#z
withFragment(NULL) => https://user:pw@ex.com:8080/p?q
withFragment('a#b') Uri\InvalidUriException: The specified fragment is malformed
https://user:pw@ex.com:8080/p?q#f
rel withUserInfo => rel withUserInfo Cannot set a userinfo without having a host
rel withPort => rel withPort Cannot set a port without having a host
rel withHost => //h/rel
rel withPath => x
rel withPath => /.//x
http://u@h:1/ without host => http://u@h:1/ Cannot remove the host from a URI that has a userinfo
http://h:1/ without host => http://h:1/ Cannot remove the host from a URI that has a port
http://h/ without host => http:/
