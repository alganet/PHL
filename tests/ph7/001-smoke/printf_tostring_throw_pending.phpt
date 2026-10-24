--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
the printf family finishes its format when a __toString() throws, and raises the exception after
--FILE--
<?php
class PfpThrows { function __toString(): string { echo "[ts]"; throw new Exception('t'); } }
class PfpOk { function __toString(): string { echo "[ok]"; return 'K'; } }
class PfpInner { function __toString(): string { try { throw new Exception('inner'); } catch (Exception $e) { return 'I:' . $e->getMessage(); } } }
class PfpNested { function __toString(): string { try { return sprintf('%s.%s', new PfpThrows, 'x'); } catch (Exception $e) { return 'N:' . $e->getMessage(); } } }
function pfp_show($e) { echo get_class($e), ':', $e->getMessage(); while ($e = $e->getPrevious()) echo ' <- ', get_class($e), ':', $e->getMessage(); echo "\n"; }
try { printf("a%sb%dc%sd\n", new PfpThrows, 5, new PfpOk); } catch (Exception $e) { pfp_show($e); }
$pfp_h = fopen('php://memory', 'w+');
try { fprintf($pfp_h, "f%s|%5s|\n", new PfpThrows, new PfpOk); } catch (Exception $e) { rewind($pfp_h); echo stream_get_contents($pfp_h); pfp_show($e); }
fclose($pfp_h);
try { vprintf("v%s%s\n", [new PfpThrows, 'q']); } catch (Exception $e) { pfp_show($e); }
try { echo sprintf("%2\$s %1\$s", new PfpThrows, new PfpOk), "\n"; } catch (Exception $e) { pfp_show($e); }
try { printf("A%sB%sC\n", new PfpThrows, new stdClass); } catch (Throwable $e) { pfp_show($e); }
try { printf("A%sB%sC\n", new stdClass, new PfpThrows); } catch (Throwable $e) { pfp_show($e); }
try { printf("A%sB%sC\n", new PfpThrows); } catch (Throwable $e) { pfp_show($e); }
try { printf("A%sB%zC\n", new PfpThrows, 1); } catch (Throwable $e) { pfp_show($e); }
printf("%s|%s\n", new PfpInner, new PfpNested);
set_error_handler(function ($n, $m) { throw new RuntimeException($m); });
try { printf("e%s|%s|%d\n", [1], new PfpThrows, 4); } catch (Throwable $e) { pfp_show($e); }
restore_error_handler();
ob_start(); try { printf("ob%s.\n", new PfpThrows); } catch (Throwable $e) { echo "c:"; } $pfp_o = ob_get_clean(); var_dump($pfp_o);
--EXPECT--
[ts]ab5cd
Exception:t
[ts]f|     |
Exception:t
[ts]vq
Exception:t
[ok][ts]Exception:t
[ts]ABC
Exception:t
ABC
Error:Object of class stdClass could not be converted to string
[ts]ArgumentCountError:3 arguments are required, 2 given <- Exception:t
[ts]ValueError:Unknown format specifier "z" <- Exception:t
[ts]I:inner|N:t
eArray||4
RuntimeException:Array to string conversion
string(10) "[ts]ob.
c:"
