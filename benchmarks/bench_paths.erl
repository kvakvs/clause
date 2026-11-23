%% Slow paths found by the long-test review (plan 20 tier OPT4): ETS bulk operations and portions, small-map
%% updates through variable atom keys, raise and catch, the process dictionary, unicode forms and list probes.
-module(bench_paths).
-export([main/1, id/1]).

-define(OBJECTS, 100000).
-define(UPDATES, 78000).

main(_Args) ->
    Objects = [{K, K rem 7} || K <- lists:seq(1, ?OBJECTS)],
    bench_util:run("paths.ets_insert_set", 5, fun() -> inserted(set, Objects) end),
    bench_util:run("paths.ets_insert_ordered", 5, fun() -> inserted(ordered_set, Objects) end),
    %% The same keys out of order (100003 is prime, so the keys stay distinct): no in-order shortcut applies.
    Shuffled = [{(K * 7919) rem 100003, K rem 7} || K <- lists:seq(1, ?OBJECTS)],
    bench_util:run("paths.ets_insert_shuffled", 5, fun() -> inserted(ordered_set, Shuffled) end),
    Set = ets:new(t, [set, public]),
    ets:insert(Set, Objects),
    bench_util:run("paths.ets_tab2list", 5, fun() -> length(ets:tab2list(Set)) end),
    bench_util:run("paths.ets_interleaved", 3, fun() -> interleaved(Objects) end),
    Keys30 = atom_keys(30, ?UPDATES),
    Keys8 = atom_keys(8, ?UPDATES),
    bench_util:run("paths.map_update_with_30", 3, fun() -> update_with(Keys30, #{}) end),
    bench_util:run("paths.map_put_get_30", 3, fun() -> put_get(Keys30, #{}) end),
    bench_util:run("paths.map_update_with_8", 3, fun() -> update_with(Keys8, #{}) end),
    bench_util:run("paths.raise_catch", 3, fun() -> guarded(500000, 0) end),
    bench_util:run("paths.dictionary_tuple_keys", 3, fun() -> dictionary(2000) end),
    bench_util:run("paths.dictionary_atom_keys", 3, fun() -> few_keys(500000, 0) end),
    Points = code_points(),
    bench_util:run("paths.unicode_nfc", 3, fun() -> forms(fun unicode:characters_to_nfc_list/1, Points, 0) end),
    bench_util:run("paths.unicode_nfd", 3, fun() -> forms(fun unicode:characters_to_nfd_list/1, Points, 0) end),
    bench_util:run("paths.unicode_nfkc", 3, fun() -> forms(fun unicode:characters_to_nfkc_list/1, Points, 0) end),
    bench_util:run("paths.unicode_nfkd", 3, fun() -> forms(fun unicode:characters_to_nfkd_list/1, Points, 0) end),
    bench_util:run("paths.unicode_category", 3, fun() -> categories(Points, 0) end),
    bench_util:run("paths.unicode_property", 3, fun() -> properties(Points, 0) end),
    List = lists:seq(1, ?UPDATES),
    bench_util:run("paths.list_split", 3, fun() -> splits(1000, List, 0) end),
    bench_util:run("paths.list_length", 3, fun() -> lengths(1000, List, 0) end),
    Odd = lists:seq(1, ?UPDATES, 2),
    Even = lists:seq(2, ?UPDATES, 2),
    bench_util:run("paths.list_merge", 20, fun() -> length(lists:merge(id(Odd), id(Even))) end),
    bench_util:done("bench_paths").

id(X) -> X.

%% A new table of Type holding Objects, deleted again.
inserted(Type, Objects) ->
    T = ets:new(t, [Type, public]),
    ets:insert(T, Objects),
    Size = ets:info(T, size),
    ets:delete(T),
    Size.

%% Each long operation runs in its own process while two others exchange messages (the ets_portions golden case).
interleaved(Objects) ->
    [
        exchanged(Objects, fun(T) -> length(ets:tab2list(T)) end),
        exchanged(Objects, fun(T) -> length(ets:select(T, [{'$1', [], ['$1']}])) end),
        exchanged(Objects, fun(T) -> ets:select_count(T, [{'_', [], [true]}]) end),
        exchanged(Objects, fun(T) -> ets:delete_all_objects(T) end),
        exchanged(Objects, fun(T) -> ets:delete(T) end)
    ].

exchanged(Objects, Operation) ->
    Main = self(),
    T = ets:new(t, [set, public]),
    ets:insert(T, Objects),
    Counter = ets:new(counter, [public]),
    ets:insert(Counter, {n, 0}),
    Pong = spawn(fun() -> pong() end),
    {Ping, Watch} = spawn_monitor(fun() -> ping(Counter, Pong) end),
    started(Counter),
    spawn(fun() ->
        Before = ets:lookup_element(Counter, n, 2),
        Result = Operation(T),
        After = ets:lookup_element(Counter, n, 2),
        Main ! {done, Result, After > Before}
    end),
    receive
        {done, Result, Moved} -> ok
    end,
    Ping ! stop,
    receive
        {'DOWN', Watch, process, Ping, _} -> ok
    end,
    ets:delete(Counter),
    _ = [ets:delete(T) || lists:member(T, ets:all())],
    {Result, Moved}.

%% Wait for the first exchange without sleeping.
started(Counter) ->
    case ets:lookup_element(Counter, n, 2) of
        0 ->
            erlang:yield(),
            started(Counter);
        _ ->
            ok
    end.

ping(Counter, Pong) ->
    ets:update_counter(Counter, n, 1),
    Pong ! {ping, self()},
    receive
        pong -> ok
    end,
    receive
        stop -> Pong ! stop
    after 0 -> ping(Counter, Pong)
    end.

pong() ->
    receive
        {ping, From} ->
            From ! pong,
            pong();
        stop ->
            ok
    end.

%% Count atoms cycling through Size keys, as a fold counting unicode categories did.
atom_keys(Size, Count) ->
    Atoms = list_to_tuple([list_to_atom("key_" ++ integer_to_list(N)) || N <- lists:seq(1, Size)]),
    [element(N rem Size + 1, Atoms) || N <- lists:seq(1, Count)].

update_with([], Map) -> maps:size(Map);
update_with([K | Keys], Map) -> update_with(Keys, maps:update_with(K, fun(N) -> N + 1 end, 1, Map)).

put_get([], Map) -> maps:size(Map);
put_get([K | Keys], Map) -> put_get(Keys, Map#{K => maps:get(K, Map, 0) + 1}).

%% A loop that raises and catches an error every other step (the tail_calls golden case).
guarded(0, Acc) ->
    Acc;
guarded(N, Acc) ->
    Step =
        try
            checked(N)
        catch
            error:odd -> 1
        end,
    guarded(N - 1, Acc + id(Step)).

checked(N) when N rem 2 =:= 1 -> error(odd);
checked(_) -> 2.

%% Count put/2 and get/1 of tuple keys in a process of its own (bench_util runs each call in the kernel's process).
dictionary(Count) ->
    Keys = [{n, N} || N <- lists:seq(1, Count)],
    _ = [put(K, N) || {n, N} = K <- Keys],
    Sum = lists:sum([get(K) || K <- Keys]),
    _ = [erase(K) || K <- Keys],
    Sum.

%% The negative control of the dictionary index: a dictionary of four atom keys, searched entry by entry.
few_keys(0, Acc) ->
    Acc;
few_keys(N, Acc) ->
    put(first, N),
    put(second, N),
    put(third, N),
    put(fourth, N),
    few_keys(N - 1, Acc + get(fourth) + get(first)).

%% The sweep of the unicode_forms golden case: every code point below U+3400, every 17th above, no surrogates.
code_points() ->
    lists:seq(0, 16#33FF) ++ lists:seq(16#3400, 16#D7FF, 17) ++ lists:seq(16#E000, 16#10FFFF, 17).

forms(_Form, [], Acc) -> Acc;
forms(Form, [C | Rest], Acc) -> forms(Form, Rest, Acc + length(Form([C]))).

categories([], Acc) -> Acc;
categories([C | Rest], Acc) -> categories(Rest, Acc + category(C)).

category(C) ->
    case unicode:category(C) of
        {letter, _} -> 1;
        _ -> 0
    end.

properties([], Acc) ->
    Acc;
properties([C | Rest], Acc) ->
    case unicode:is_whitespace(C) orelse unicode:is_id_start(C) of
        true -> properties(Rest, Acc + 1);
        false -> properties(Rest, Acc)
    end.

splits(0, _List, Acc) ->
    Acc;
splits(N, List, Acc) ->
    {Front, _} = lists:split(1000, List),
    splits(N - 1, List, Acc + hd(Front)).

lengths(0, _List, Acc) -> Acc;
lengths(N, List, Acc) -> lengths(N - 1, List, Acc + length(id(List))).
