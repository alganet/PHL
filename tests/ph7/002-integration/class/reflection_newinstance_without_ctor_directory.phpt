--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
newInstanceWithoutConstructor() makes a Directory, whose methods then find no stream
--FILE--
<?php
$o = (new ReflectionClass('Directory'))->newInstanceWithoutConstructor();
var_dump($o);
try { var_dump($o->read()); } catch (Throwable $e) { echo get_class($e),": ",$e->getMessage(),"\n"; }
try { var_dump($o->path); } catch (Throwable $e) { echo get_class($e),": ",$e->getMessage(),"\n"; }
try { $o->close(); } catch (Throwable $e) { echo get_class($e),": ",$e->getMessage(),"\n"; }
try { $o->rewind(); } catch (Throwable $e) { echo get_class($e),": ",$e->getMessage(),"\n"; }
try { var_dump(readdir($o)); } catch (Throwable $e) { echo get_class($e),": ",$e->getMessage(),"\n"; }
try { $p = clone $o; } catch (Throwable $e) { echo get_class($e),": ",$e->getMessage(),"\n"; }
try { (new ReflectionClass('Directory'))->newInstance(); } catch (Throwable $e) { echo get_class($e),": ",$e->getMessage(),"\n"; }
try { (new ReflectionClass('Directory'))->newLazyGhost(function(){}); echo "lazy ok\n"; } catch (Throwable $e) { echo get_class($e),": ",$e->getMessage(),"\n"; }
--EXPECT--
object(Directory)#2 (0) {
  ["path"]=>
  uninitialized(string)
  ["handle"]=>
  uninitialized(mixed)
}
Error: Internal directory stream has been altered
Error: Typed property Directory::$path must not be accessed before initialization
Error: Internal directory stream has been altered
Error: Internal directory stream has been altered
TypeError: readdir(): Argument #1 ($dir_handle) must be of type resource or null, Directory given
Error: Trying to clone an uncloneable object of class Directory
Error: Cannot directly construct Directory, use dir() instead
Error: Cannot make instance of internal class lazy: Directory is internal
