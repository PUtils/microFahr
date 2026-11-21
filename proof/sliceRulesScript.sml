(* What proofs about slice programs use: runs taken apart one statement at a time, rules for while with an invariant, one of them
   with a measure, so that a loop is proved to end, rules for a call and for reading an array, and an
   interpreter, proved to agree with runs, so that an example can run a function by evaluation. *)
Theory sliceRules
Ancestors
  slice arithmetic
Libs
  intLib

(* ---- runs, one statement at a time ---- *)

Theorem runs_skip:
  !env env'. runs env Skip env' <=> env' = env
Proof
  rw[Once runs_cases] >> metis_tac[]
QED

Theorem runs_assign:
  !x e env env'. runs env (Assign x e) env' <=> env' = (x =+ eval env e) env
Proof
  rw[Once runs_cases] >> metis_tac[]
QED

Theorem runs_seq:
  !a b env env'. runs env (Seq a b) env' <=> ?mid. runs env a mid /\ runs mid b env'
Proof
  rw[Once runs_cases]
QED

Theorem runs_if:
  !c a b env env'.
    runs env (If c a b) env' <=> (test env c = SOME T /\ runs env a env') \/ (test env c = SOME F /\ runs env b env')
Proof
  rw[Once runs_cases] >> metis_tac[]
QED

(* The same, with the test's value as a condition, so that a proof can split on it. *)
Theorem runs_if_cond:
  !c a b env env'.
    runs env (If c a b) env' <=> ?v. test env c = SOME v /\ if v then runs env a env' else runs env b env'
Proof
  rw[runs_if] >> Cases_on `test env c` >> simp[] >> Cases_on `x` >> simp[]
QED

(* A call runs the function on its arguments' values, and puts what it returns in its local. *)
Theorem runs_call:
  !x b r args env env'.
    runs env (Call x b r args) env' <=> ?e. runs (args_env (MAP (eval env) args)) b e /\ env' = (x =+ eval e r) env
Proof
  rw[Once runs_cases] >> metis_tac[]
QED

(* A loop that runs to its end keeps any invariant its body keeps, and stops where its test is false. *)
Theorem while_rule:
  !P c b env env'.
    runs env (While c b) env' /\ P env /\ (!e e'. P e /\ test e c = SOME T /\ runs e b e' ==> P e') ==>
    P env' /\ test env' c = SOME F
Proof
  rpt gen_tac >> strip_tac >>
  qsuff_tac `!env s env'. runs env s env' ==> s = While c b /\ P env ==> P env' /\ test env' c = SOME F`
  >- metis_tac[] >>
  qpat_x_assum `runs _ _ _` kall_tac >> qpat_x_assum `P env` kall_tac >>
  ho_match_mp_tac runs_strongind >> SIMP_TAC (srw_ss()) [] >> metis_tac[]
QED

(* A loop ends if its invariant holds, the test has a value wherever the invariant holds, and each turn of the body ends, keeps the
   invariant and takes the measure down, which the invariant keeps from going below 0. Then it stops where its test is false. *)
Theorem while_terminates:
  !P M c b env.
    P env /\ (!e. P e ==> 0 <= M e /\ ?v. test e c = SOME v) /\
    (!e. P e /\ test e c = SOME T ==> ?e'. runs e b e' /\ P e' /\ M e' < M e) ==>
    ?env'. runs env (While c b) env' /\ P env' /\ test env' c = SOME F
Proof
  rpt gen_tac >> strip_tac >>
  qsuff_tac `!k x. integer$Num (M x) = k /\ P x ==> ?y. runs x (While c b) y /\ P y /\ test y c = SOME F`
  >- metis_tac[] >>
  completeInduct_on `k` >> rpt strip_tac >>
  `0 <= M x /\ ?v. test x c = SOME v` by metis_tac[] >>
  Cases_on `v`
  >- (`?x'. runs x b x' /\ P x' /\ M x' < M x` by metis_tac[] >>
      `0 <= M x'` by metis_tac[] >>
      `integer$Num (M x') < integer$Num (M x)` by intLib.ARITH_TAC >>
      first_x_assum (qspec_then `integer$Num (M x')` mp_tac) >> impl_tac >- gvs[] >>
      disch_then (qspec_then `x'` mp_tac) >> impl_tac >- simp[] >> strip_tac >>
      qexists `y` >> simp[] >> simp[Once runs_cases] >> metis_tac[])
  >- (qexists `x` >> simp[Once runs_cases])
QED

(* A statement that ends ends in one place, so a theorem about every end is about the one it has. *)
Theorem runs_deterministic:
  !env s e1 e2. runs env s e1 /\ runs env s e2 ==> e1 = e2
Proof
  `!env s e1. runs env s e1 ==> !e2. runs env s e2 ==> e1 = e2` suffices_by metis_tac[] >>
  ho_match_mp_tac runs_ind >> rpt strip_tac >>
  qpat_x_assum `runs _ _ e2` (strip_assume_tac o ONCE_REWRITE_RULE [runs_cases]) >> gvs[] >> metis_tac[]
QED

(* ---- Calls: what a theorem about the function called says, used where it is called ---- *)

(* A call ends where the function ends, run on the arguments' values: so a theorem that the function ends, with a result, is one that the
   call ends, with the result in its local. *)
Theorem call_ends:
  !x b r args env e. runs (args_env (MAP (eval env) args)) b e ==> runs env (Call x b r args) ((x =+ eval e r) env)
Proof
  rw[runs_call] >> metis_tac[]
QED

(* And where a call ends, its local holds what the function returns, wherever the function ends: a theorem about every end of the
   function is one about the call. *)
Theorem call_result:
  !x b r args env env' P.
    runs env (Call x b r args) env' /\ (!e. runs (args_env (MAP (eval env) args)) b e ==> P (eval e r)) ==>
    ?v. P v /\ env' = (x =+ v) env
Proof
  rw[runs_call] >> metis_tac[]
QED

(* Two statements, run one after the other, through a state a proof names. *)
Theorem seq_runs:
  !env a b m e. runs env a m /\ runs m b e ==> runs env (Seq a b) e
Proof
  rw[runs_seq] >> metis_tac[]
QED

(* The arguments' values, local by local. *)
Theorem args_env_values:
  !vs i. args_env vs i = if i < LENGTH vs then EL i vs else Undefined
Proof
  rw[args_env_def]
QED

(* ---- Arrays ---- *)

(* A read of an element, by the index's value. *)
Theorem eval_index:
  !env a i. eval env (Index a i) = index (eval env a) (eval env i)
Proof
  rw[eval_def]
QED

Theorem index_in_range:
  !vs i. 0 <= i /\ i < &LENGTH vs ==> index (Arr vs) (Num i) = EL (integer$Num i) vs
Proof
  rw[index_def]
QED

(* A grid, such as a u8[H][W]: an array of rows of numbers, each as long as the first. height and width are its sizes, and cell a y x
   is the number at row y, column x. *)
Definition elements_def:
  (elements (Arr vs) = vs) /\ (elements _ = [])
End

Definition height_def:
  height a = (&LENGTH (elements a) : int)
End

Definition width_def:
  width a = (&LENGTH (elements (index a (Num 0))) : int)
End

Definition is_grid_def:
  is_grid a <=>
    (?rows. a = Arr rows) /\
    !y. 0 <= y /\ y < height a ==>
        ?cs. index a (Num y) = Arr cs /\ &LENGTH cs = width a /\ EVERY (\c. ?n. c = Num n) cs
End

Definition cell_def:
  cell a y x = case index (index a (Num y)) (Num x) of Num n => n | _ => 0
End

(* A read inside a grid is its cell. As a rewrite, with its conditions decided by arithmetic, given is_grid and the sizes. *)
Theorem index_grid:
  !a y x. is_grid a /\ 0 <= y /\ y < height a /\ 0 <= x /\ x < width a ==> index (index a (Num y)) (Num x) = Num (cell a y x)
Proof
  rw[is_grid_def] >> first_x_assum (qspec_then `y` mp_tac) >> rw[] >>
  simp[cell_def] >> simp[index_def] >> gvs[listTheory.EVERY_EL] >>
  `integer$Num x < LENGTH cs` by intLib.ARITH_TAC >> first_x_assum drule >> rw[] >> simp[]
QED

(* Where a loop that counts up to a bound ends: below it no more, and not past it, so at it. As a rewrite, with its condition decided by
   arithmetic, so that what the invariant says of the counter is said of the bound. *)
Theorem int_le_antisym:
  !a b : int. b <= a ==> (a <= b <=> a = b)
Proof
  intLib.ARITH_TAC
QED

(* How many cells of a grid are not 0: in row y, before column x, and in the rows before y, each w wide. *)
Definition row_count_def:
  (row_count a y 0 = (0 : int)) /\
  (row_count a y (SUC k) = row_count a y k + if cell a y (&k) = 0 then 0 else 1)
End

Definition row_nonzero_def:
  row_nonzero a y (x : int) = row_count a y (integer$Num x)
End

Definition rows_count_def:
  (rows_count a w 0 = (0 : int)) /\
  (rows_count a w (SUC k) = rows_count a w k + row_nonzero a (&k) w)
End

Definition grid_nonzero_def:
  grid_nonzero a (y : int) w = rows_count a w (integer$Num y)
End

Theorem row_nonzero_zero:
  !a y. row_nonzero a y 0 = 0
Proof
  rw[row_nonzero_def, row_count_def]
QED

Theorem row_nonzero_next:
  !a y x. 0 <= x ==> row_nonzero a y (x + 1) = row_nonzero a y x + if cell a y x = 0 then 0 else 1
Proof
  rw[row_nonzero_def] >> `integer$Num (x + 1) = SUC (integer$Num x)` by intLib.ARITH_TAC >>
  `&integer$Num x = x` by intLib.ARITH_TAC >> simp[row_count_def]
QED

Theorem grid_nonzero_zero:
  !a w. grid_nonzero a 0 w = 0
Proof
  rw[grid_nonzero_def, rows_count_def]
QED

Theorem grid_nonzero_next:
  !a y w. 0 <= y ==> grid_nonzero a (y + 1) w = grid_nonzero a y w + row_nonzero a y w
Proof
  rw[grid_nonzero_def] >> `integer$Num (y + 1) = SUC (integer$Num y)` by intLib.ARITH_TAC >>
  `&integer$Num y = y` by intLib.ARITH_TAC >> simp[rows_count_def]
QED

(* ---- An interpreter, with fuel, equal to runs ---- *)

Definition interp_def:
  (interp 0 env s = NONE) /\
  (interp (SUC k) env Skip = SOME env) /\
  (interp (SUC k) env (Assign x e) = SOME ((x =+ eval env e) env)) /\
  (interp (SUC k) env (Seq a b) = case interp k env a of SOME e1 => interp k e1 b | NONE => NONE) /\
  (interp (SUC k) env (If c a b) =
     case test env c of SOME T => interp k env a | SOME F => interp k env b | NONE => NONE) /\
  (interp (SUC k) env (While c b) =
     case test env c of
       SOME T => (case interp k env b of SOME e1 => interp k e1 (While c b) | NONE => NONE)
     | SOME F => SOME env
     | NONE => NONE) /\
  (interp (SUC k) env (Call x b r args) =
     case interp k (args_env (MAP (eval env) args)) b of SOME e => SOME ((x =+ eval e r) env) | NONE => NONE)
End

Theorem interp_runs:
  !k env s env'. interp k env s = SOME env' ==> runs env s env'
Proof
  Induct >> simp[interp_def] >> Cases_on `s` >>
  rw[interp_def, AllCaseEqs()] >> rw[Once runs_cases] >> metis_tac[]
QED

Theorem interp_more_fuel:
  !k env s env' j. interp k env s = SOME env' ==> interp (k + j) env s = SOME env'
Proof
  Induct >> simp[interp_def] >> rpt gen_tac >> Cases_on `s` >>
  simp[interp_def, ADD_CLAUSES, AllCaseEqs()] >> rw[] >> gvs[] >> metis_tac[]
QED

Theorem runs_interp:
  !env s env'. runs env s env' ==> ?k. interp k env s = SOME env'
Proof
  ho_match_mp_tac runs_ind >> rw[]
  >- (qexists `SUC 0` >> simp[interp_def])
  >- (qexists `SUC 0` >> simp[interp_def])
  >- (qexists `SUC (k + k')` >>
      `interp (k + k') env s = SOME env' /\ interp (k + k') env' s' = SOME env''`
        by metis_tac[interp_more_fuel, ADD_COMM] >>
      simp[interp_def])
  >- (qexists `SUC k` >> simp[interp_def])
  >- (qexists `SUC k` >> simp[interp_def])
  >- (qexists `SUC 0` >> simp[interp_def])
  >- (qexists `SUC (k + k')` >>
      `interp (k + k') env s = SOME env' /\ interp (k + k') env' (While c s) = SOME env''`
        by metis_tac[interp_more_fuel, ADD_COMM] >>
      simp[interp_def])
  >- (qexists `SUC k` >> simp[interp_def])
QED

Theorem runs_iff_interp:
  !env s env'. runs env s env' <=> ?k. interp k env s = SOME env'
Proof
  metis_tac[runs_interp, interp_runs]
QED

(* ---- A function called by an example: its parameters are its first locals (args_env), every other local starts Undefined ---- *)

Definition call_def:
  call body result args fuel =
    case interp fuel (args_env args) body of SOME e => SOME (eval e result) | NONE => NONE
End

Theorem call_runs:
  !body result args fuel v.
    call body result args fuel = SOME v ==> ?env'. runs (args_env args) body env' /\ eval env' result = v
Proof
  rw[call_def, AllCaseEqs()] >> metis_tac[interp_runs]
QED
