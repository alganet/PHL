--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Uri\WhatWg\Url parses by the URL Standard: special schemes, hosts, paths, percent-encoding
--FILE--
<?php
use Uri\WhatWg\Url;

$inputs = [
    "  HTTPS://user:p%40ss@EXAMPLE.com:443/a/./b/../c d?q=1 2&x=<y>#frag ment\t",
    'http://0x7f.1/', 'http://1.2.3/', 'http://[0:0:0:0:0:FFFF:1.2.3.4]:8080/x', 'http://[1:0:0:2:0:0:0:3]/',
    'HTTP:\\\\h\\a\\b', 'ws://h:80/', 'wss://h:443/', 'ftp://h:21/', 'http://h:65535/',
    'file:///C|/dir/../file', 'file://LOCALHOST/x', 'file:x/y',
    'foo://Host:9/p?q#f', 'foo:/a/./b', 'foo:opaque path ?q', 'mailto:a@b.c', 'data:text/plain,a b',
    'http://ex%41mple.com/', 'http://EX%41MPLE.com/', 'http://exa%C3%A9mple.com/',
    "http://x/\xc3\xa9?\xc3\xa9#\xc3\xa9", 'http://x/%7e%2F%zz',
];
foreach ($inputs as $s) {
    $u = Url::parse($s);
    echo json_encode($s), "\n";
    foreach (['Scheme', 'Username', 'Password', 'AsciiHost', 'UnicodeHost', 'Port', 'Path', 'Query', 'Fragment'] as $part) {
        printf("  %-11s %s\n", $part, var_export($u->{"get$part"}(), true));
    }
    echo "  ", $u->toAsciiString(), "\n  ", $u->toUnicodeString(), "\n";
}
foreach (['http://a b/', 'http:', 'http://[::1', 'http://h:99999/', 'x', 'http://1.2.3.4.5/', 'http://xn--/'] as $bad) {
    var_dump(Url::parse($bad));
}
--EXPECT--
"  HTTPS:\/\/user:p%40ss@EXAMPLE.com:443\/a\/.\/b\/..\/c d?q=1 2&x=<y>#frag ment\t"
  Scheme      'https'
  Username    'user'
  Password    'p%40ss'
  AsciiHost   'example.com'
  UnicodeHost 'example.com'
  Port        NULL
  Path        '/a/c%20d'
  Query       'q=1%202&x=%3Cy%3E'
  Fragment    'frag%20ment'
  https://user:p%40ss@example.com/a/c%20d?q=1%202&x=%3Cy%3E#frag%20ment
  https://user:p%40ss@example.com/a/c%20d?q=1%202&x=%3Cy%3E#frag%20ment
"http:\/\/0x7f.1\/"
  Scheme      'http'
  Username    NULL
  Password    NULL
  AsciiHost   '127.0.0.1'
  UnicodeHost '127.0.0.1'
  Port        NULL
  Path        '/'
  Query       NULL
  Fragment    NULL
  http://127.0.0.1/
  http://127.0.0.1/
"http:\/\/1.2.3\/"
  Scheme      'http'
  Username    NULL
  Password    NULL
  AsciiHost   '1.2.0.3'
  UnicodeHost '1.2.0.3'
  Port        NULL
  Path        '/'
  Query       NULL
  Fragment    NULL
  http://1.2.0.3/
  http://1.2.0.3/
"http:\/\/[0:0:0:0:0:FFFF:1.2.3.4]:8080\/x"
  Scheme      'http'
  Username    NULL
  Password    NULL
  AsciiHost   '[::ffff:102:304]'
  UnicodeHost '[::ffff:102:304]'
  Port        8080
  Path        '/x'
  Query       NULL
  Fragment    NULL
  http://[::ffff:102:304]:8080/x
  http://[::ffff:102:304]:8080/x
"http:\/\/[1:0:0:2:0:0:0:3]\/"
  Scheme      'http'
  Username    NULL
  Password    NULL
  AsciiHost   '[1:0:0:2::3]'
  UnicodeHost '[1:0:0:2::3]'
  Port        NULL
  Path        '/'
  Query       NULL
  Fragment    NULL
  http://[1:0:0:2::3]/
  http://[1:0:0:2::3]/
"HTTP:\\\\h\\a\\b"
  Scheme      'http'
  Username    NULL
  Password    NULL
  AsciiHost   'h'
  UnicodeHost 'h'
  Port        NULL
  Path        '/a/b'
  Query       NULL
  Fragment    NULL
  http://h/a/b
  http://h/a/b
"ws:\/\/h:80\/"
  Scheme      'ws'
  Username    NULL
  Password    NULL
  AsciiHost   'h'
  UnicodeHost 'h'
  Port        NULL
  Path        '/'
  Query       NULL
  Fragment    NULL
  ws://h/
  ws://h/
"wss:\/\/h:443\/"
  Scheme      'wss'
  Username    NULL
  Password    NULL
  AsciiHost   'h'
  UnicodeHost 'h'
  Port        NULL
  Path        '/'
  Query       NULL
  Fragment    NULL
  wss://h/
  wss://h/
"ftp:\/\/h:21\/"
  Scheme      'ftp'
  Username    NULL
  Password    NULL
  AsciiHost   'h'
  UnicodeHost 'h'
  Port        NULL
  Path        '/'
  Query       NULL
  Fragment    NULL
  ftp://h/
  ftp://h/
"http:\/\/h:65535\/"
  Scheme      'http'
  Username    NULL
  Password    NULL
  AsciiHost   'h'
  UnicodeHost 'h'
  Port        65535
  Path        '/'
  Query       NULL
  Fragment    NULL
  http://h:65535/
  http://h:65535/
"file:\/\/\/C|\/dir\/..\/file"
  Scheme      'file'
  Username    NULL
  Password    NULL
  AsciiHost   ''
  UnicodeHost ''
  Port        NULL
  Path        '/C:/file'
  Query       NULL
  Fragment    NULL
  file:///C:/file
  file:///C:/file
"file:\/\/LOCALHOST\/x"
  Scheme      'file'
  Username    NULL
  Password    NULL
  AsciiHost   ''
  UnicodeHost ''
  Port        NULL
  Path        '/x'
  Query       NULL
  Fragment    NULL
  file:///x
  file:///x
"file:x\/y"
  Scheme      'file'
  Username    NULL
  Password    NULL
  AsciiHost   ''
  UnicodeHost ''
  Port        NULL
  Path        '/x/y'
  Query       NULL
  Fragment    NULL
  file:///x/y
  file:///x/y
"foo:\/\/Host:9\/p?q#f"
  Scheme      'foo'
  Username    NULL
  Password    NULL
  AsciiHost   'Host'
  UnicodeHost 'host'
  Port        9
  Path        '/p'
  Query       'q'
  Fragment    'f'
  foo://Host:9/p?q#f
  foo://host:9/p?q#f
"foo:\/a\/.\/b"
  Scheme      'foo'
  Username    NULL
  Password    NULL
  AsciiHost   NULL
  UnicodeHost NULL
  Port        NULL
  Path        '/a/b'
  Query       NULL
  Fragment    NULL
  foo:/a/b
  foo:/a/b
"foo:opaque path ?q"
  Scheme      'foo'
  Username    NULL
  Password    NULL
  AsciiHost   NULL
  UnicodeHost NULL
  Port        NULL
  Path        'opaque path%20'
  Query       'q'
  Fragment    NULL
  foo:opaque path%20?q
  foo:opaque path%20?q
"mailto:a@b.c"
  Scheme      'mailto'
  Username    NULL
  Password    NULL
  AsciiHost   NULL
  UnicodeHost NULL
  Port        NULL
  Path        'a@b.c'
  Query       NULL
  Fragment    NULL
  mailto:a@b.c
  mailto:a@b.c
"data:text\/plain,a b"
  Scheme      'data'
  Username    NULL
  Password    NULL
  AsciiHost   NULL
  UnicodeHost NULL
  Port        NULL
  Path        'text/plain,a b'
  Query       NULL
  Fragment    NULL
  data:text/plain,a b
  data:text/plain,a b
"http:\/\/ex%41mple.com\/"
  Scheme      'http'
  Username    NULL
  Password    NULL
  AsciiHost   'exAmple.com'
  UnicodeHost 'example.com'
  Port        NULL
  Path        '/'
  Query       NULL
  Fragment    NULL
  http://exAmple.com/
  http://example.com/
"http:\/\/EX%41MPLE.com\/"
  Scheme      'http'
  Username    NULL
  Password    NULL
  AsciiHost   'EXAMPLE.com'
  UnicodeHost 'example.com'
  Port        NULL
  Path        '/'
  Query       NULL
  Fragment    NULL
  http://EXAMPLE.com/
  http://example.com/
"http:\/\/exa%C3%A9mple.com\/"
  Scheme      'http'
  Username    NULL
  Password    NULL
  AsciiHost   'xn--example-dya.com'
  UnicodeHost 'exaémple.com'
  Port        NULL
  Path        '/'
  Query       NULL
  Fragment    NULL
  http://xn--example-dya.com/
  http://exaémple.com/
"http:\/\/x\/\u00e9?\u00e9#\u00e9"
  Scheme      'http'
  Username    NULL
  Password    NULL
  AsciiHost   'x'
  UnicodeHost 'x'
  Port        NULL
  Path        '/%C3%A9'
  Query       '%C3%A9'
  Fragment    '%C3%A9'
  http://x/%C3%A9?%C3%A9#%C3%A9
  http://x/%C3%A9?%C3%A9#%C3%A9
"http:\/\/x\/%7e%2F%zz"
  Scheme      'http'
  Username    NULL
  Password    NULL
  AsciiHost   'x'
  UnicodeHost 'x'
  Port        NULL
  Path        '/%7e%2F%zz'
  Query       NULL
  Fragment    NULL
  http://x/%7e%2F%zz
  http://x/%7e%2F%zz
NULL
NULL
NULL
NULL
NULL
NULL
NULL
