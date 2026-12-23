# 09 --- Technical Risk Register

  ------------------------------------------------------------------------------------------------
  ID          Risk              Impact      Likelihood   Mitigation            Trigger
  ----------- ----------------- ----------- ------------ --------------------- -------------------
  R-01        WebGPU            High        Medium       Feature detection;    Device cannot
              unavailable or                             supported-browser     initialise
              inconsistent                               policy; evaluate      
                                                         fallback              

  R-02        WASM memory       High        High         Budgeting, streaming, Memory growth or
              pressure                                   telemetry             allocation failure

  R-03        Threading         High        Medium       Configure COOP/COEP   SharedArrayBuffer
              requires                                   and validate CDN      unavailable
              cross-origin                                                     
              isolation                                                        

  R-04        Jolt WASM         High        Medium       Early                 Dependency build
              incompatibility                            compilation/runtime   fails
                                                         spike                 

  R-05        GPU performance   High        High         Adaptive profiles and Frame budget
              variance                                   benchmark matrix      exceeded

  R-06        Asset size and    High        High         Compression, LOD,     Long load or memory
              transfer cost                              streaming, CDN        spikes

  R-07        Renderer scope    High        High         Incremental passes    M1 slips or
              becomes excessive                          and measurable        unstable pipeline
                                                         milestones            

  R-08        Animation         High        Medium       Start with limited    Character
              complexity                                 locomotion set        integration stalls

  R-09        Procedural world  High        Medium       Authored landmarks    Visually incoherent
              quality                                    and constrained       terrain
                                                         generation            

  R-10        Dependency        Medium      Medium       FRONTIER-owned        Third-party types
              lock-in                                    adapters              leak

  R-11        Browser lifecycle Medium      Medium       Explicit              Tab resumes with
              causes state                               suspend/resume        invalid timing
              errors                                     handling              

  R-12        Scope expansion   High        High         Milestone acceptance  Unplanned systems
                                                         and change control    enter M0
  ------------------------------------------------------------------------------------------------

## Risk handling

-   High-impact risks must have an owner.
-   Risks are reviewed at each milestone.
-   A risk is not closed merely because work has started.
-   Closure requires evidence that the failure mode is mitigated or
    accepted.
-   New technical discoveries must be recorded in the risk register and,
    where appropriate, an ADR.
