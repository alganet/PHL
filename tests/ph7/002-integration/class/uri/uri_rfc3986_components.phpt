--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Uri\Rfc3986\Uri reads each component as written and as RFC 3986 normalizes it
--FILE--
<?php
use Uri\Rfc3986\Uri;

$inputs = [
    'HTTPS://us%65r:pa%73s@Ex%41mple.COM:00080/a/./b/../c/%7euser?q=%41&r=%2a#Fr%61g',
    'http://[::FFFF:1.2.3.4]:8080/',
    'http://[v1.fe]/x',
    'mailto:John.Doe@example.com',
    'file:///etc/hosts',
    '//example.com/x',
    '../up/./here',
    'x:a/../../b',
    'http://u@/x',
    'http://:@host/',
    'http://example.com?#',
    '',
];
foreach ($inputs as $s) {
    $u = new Uri($s);
    echo $s, "\n";
    foreach (['Scheme', 'UserInfo', 'Username', 'Password', 'Host', 'Path', 'Query', 'Fragment'] as $part) {
        $raw = $u->{"getRaw$part"}();
        $norm = $u->{"get$part"}();
        printf("  %-8s %s%s\n", $part, var_export($raw, true), $raw === $norm ? '' : ' -> ' . var_export($norm, true));
    }
    printf("  %-8s %s\n", 'Port', var_export($u->getPort(), true));
    echo "  raw: ", $u->toRawString(), "\n  str: ", $u->toString(), "\n";
}
foreach (['http://example.com/a b', 'http://h/%zz', 'http://[::1', 'http://h/p?q#f#g', 'http://host:99999999999999999999/', '1http://x'] as $bad) {
    var_dump(Uri::parse($bad));
    try {
        new Uri($bad);
    } catch (\Uri\InvalidUriException $e) {
        echo get_class($e), ": ", $e->getMessage(), "\n";
    }
}
--EXPECT--
HTTPS://us%65r:pa%73s@Ex%41mple.COM:00080/a/./b/../c/%7euser?q=%41&r=%2a#Fr%61g
  Scheme   'HTTPS' -> 'https'
  UserInfo 'us%65r:pa%73s' -> 'user:pass'
  Username 'us%65r' -> 'user'
  Password 'pa%73s' -> 'pass'
  Host     'Ex%41mple.COM' -> 'example.com'
  Path     '/a/./b/../c/%7euser' -> '/a/c/~user'
  Query    'q=%41&r=%2a' -> 'q=A&r=%2A'
  Fragment 'Fr%61g' -> 'Frag'
  Port     80
  raw: HTTPS://us%65r:pa%73s@Ex%41mple.COM:00080/a/./b/../c/%7euser?q=%41&r=%2a#Fr%61g
  str: https://user:pass@example.com:80/a/c/~user?q=A&r=%2A#Frag
http://[::FFFF:1.2.3.4]:8080/
  Scheme   'http'
  UserInfo NULL
  Username NULL
  Password NULL
  Host     '[::FFFF:1.2.3.4]' -> '[::ffff:1.2.3.4]'
  Path     '/'
  Query    NULL
  Fragment NULL
  Port     8080
  raw: http://[0000:0000:0000:0000:0000:ffff:0102:0304]:8080/
  str: http://[0000:0000:0000:0000:0000:ffff:0102:0304]:8080/
http://[v1.fe]/x
  Scheme   'http'
  UserInfo NULL
  Username NULL
  Password NULL
  Host     '[v1.fe]'
  Path     '/x'
  Query    NULL
  Fragment NULL
  Port     NULL
  raw: http://[v1.fe]/x
  str: http://[v1.fe]/x
mailto:John.Doe@example.com
  Scheme   'mailto'
  UserInfo NULL
  Username NULL
  Password NULL
  Host     NULL
  Path     'John.Doe@example.com'
  Query    NULL
  Fragment NULL
  Port     NULL
  raw: mailto:John.Doe@example.com
  str: mailto:John.Doe@example.com
file:///etc/hosts
  Scheme   'file'
  UserInfo NULL
  Username NULL
  Password NULL
  Host     ''
  Path     '/etc/hosts'
  Query    NULL
  Fragment NULL
  Port     NULL
  raw: file:///etc/hosts
  str: file:///etc/hosts
//example.com/x
  Scheme   NULL
  UserInfo NULL
  Username NULL
  Password NULL
  Host     'example.com'
  Path     '/x'
  Query    NULL
  Fragment NULL
  Port     NULL
  raw: //example.com/x
  str: //example.com/x
../up/./here
  Scheme   NULL
  UserInfo NULL
  Username NULL
  Password NULL
  Host     NULL
  Path     '../up/./here' -> '../up/here'
  Query    NULL
  Fragment NULL
  Port     NULL
  raw: ../up/./here
  str: ../up/here
x:a/../../b
  Scheme   'x'
  UserInfo NULL
  Username NULL
  Password NULL
  Host     NULL
  Path     'a/../../b' -> 'b'
  Query    NULL
  Fragment NULL
  Port     NULL
  raw: x:a/../../b
  str: x:b
http://u@/x
  Scheme   'http'
  UserInfo 'u'
  Username 'u'
  Password ''
  Host     ''
  Path     '/x'
  Query    NULL
  Fragment NULL
  Port     NULL
  raw: http://u@/x
  str: http://u@/x
http://:@host/
  Scheme   'http'
  UserInfo ':'
  Username ''
  Password ''
  Host     'host'
  Path     '/'
  Query    NULL
  Fragment NULL
  Port     NULL
  raw: http://:@host/
  str: http://:@host/
http://example.com?#
  Scheme   'http'
  UserInfo NULL
  Username NULL
  Password NULL
  Host     'example.com'
  Path     ''
  Query    ''
  Fragment ''
  Port     NULL
  raw: http://example.com?#
  str: http://example.com?#

  Scheme   NULL
  UserInfo NULL
  Username NULL
  Password NULL
  Host     NULL
  Path     ''
  Query    NULL
  Fragment NULL
  Port     NULL
  raw: 
  str: 
NULL
Uri\InvalidUriException: The specified URI is malformed
NULL
Uri\InvalidUriException: The specified URI is malformed
NULL
Uri\InvalidUriException: The specified URI is malformed
NULL
Uri\InvalidUriException: The specified URI is malformed
NULL
Uri\InvalidUriException: The port is out of range
NULL
Uri\InvalidUriException: The specified URI is malformed
