(* What proofs about slice programs use: runs taken apart one statement at a time, a rule for while with an invariant, and an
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
     | NONE => NONE)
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
QED

Theorem runs_iff_interp:
  !env s env'. runs env s env' <=> ?k. interp k env s = SOME env'
Proof
  metis_tac[runs_interp, interp_runs]
QED

(* ---- A function called: its parameters are its first locals, every other local starts Undefined ---- *)

Definition args_env_def:
  args_env (args : value list) = \i. if i < LENGTH args then EL i args else Undefined
End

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
