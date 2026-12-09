
##
## Generate additional plots for JSAT'26 journal version Paper
## "A Natively Parallel Proof Framework for Clause-Sharing SAT Solving"
## Data available at: TODO
##

import pandas as pd
import plot_lib as plots
import statistics as stats
import collections

SHOW=True

# read data
label_map = {'d': 'drup',
             'c': 'conv',
             'l': 'lrup',
             'D': 'drup-conv',
             'b': 'best',
             'B': 'best-conv'}
symbol_map = dict([ (label_map[key], key) for key in label_map])

# dfs[scale][solver][checking]
dfs = collections.defaultdict(lambda : collections.defaultdict(dict))
dfs[1]['k']['s'] = pd.read_csv('qresults-1ks.csv')  # contains pure solving data. Redundant but useful.
dfs[1]['k']['d'] = pd.read_csv('qresults-1kd.csv')
dfs[1]['k']['c'] = pd.read_csv('qresults-1kc.csv')
dfs[1]['k']['l'] = pd.read_csv('qresults-1kl.csv')
dfs[1]['k']['D'] = pd.read_csv('qresults-1kD.csv')

dfs[16]['k']['s'] = pd.read_csv('qresults-16ks.csv')
dfs[16]['k']['d'] = pd.read_csv('qresults-16kd.csv')
dfs[16]['k']['c'] = pd.read_csv('qresults-16kc.csv')
dfs[16]['k']['l'] = pd.read_csv('qresults-16kl.csv')
dfs[16]['k']['D'] = pd.read_csv('qresults-16kD.csv')

dfs[1]['p']['s'] = pd.read_csv('qresults-1ps.csv')
dfs[1]['p']['b'] = pd.read_csv('qresults-1pb.csv')

dfs[16]['p']['s'] = pd.read_csv('qresults-16ps.csv')
dfs[16]['p']['b'] = pd.read_csv('qresults-16pb.csv')

# TODO: swpa for correct data
baseline_1 = pd.read_csv('qresults-baseline1.csv')
baseline_16 = pd.read_csv('qresults-baseline16.csv')

palrup_columns = ['name', 'result', 'runtime_solve', 'runtime_check', 'runtime_val', 'success_palrup', 'runtime_lc', 'runtime_redist', 'runtime_con', 'waittime_lc', 'waittime_redist', 'waittime_con', 'proof_bytes', 'proxy_bytes', 'import_bytes', 'palrup_bytes_iqr', 'proxy_bytes_iqr', 'import_bytes_iqr']
dtype_map = {'proof_bytes': 'Int64'}
palrup_1 = pd.read_csv('qresults-proof-check-1node.txt', sep=' ', names=palrup_columns, dtype=dtype_map, header=None)
palrup_16 = pd.read_csv('qresults-proof-check-16node.txt', sep=' ', names=palrup_columns, dtype=dtype_map, header=None)


# define PAR-2 score
def par2(df, timeout=300, N=400):
    df = df[df['runtime_solve'].notnull()]
    
    nb_sat = len(df[df['result'] == 'SATISFIABLE'])
    nb_unsat = len(df[df['result'] == 'UNSATISFIABLE'])

    runtime_sat = sum(df[df['result'] == 'SATISFIABLE']['runtime_solve'])
    runtime_unsat = sum(df[df['result'] == 'UNSATISFIABLE']['runtime_solve'])

    res = {'ALL': (runtime_sat + runtime_unsat + ((N - nb_sat - nb_unsat) * timeout * 2)) / N,
           'SAT': (runtime_sat + (((N / 2) - nb_sat) * timeout * 2)) / (N / 2),
           'UNSAT': (runtime_unsat + (((N / 2) - nb_unsat) * timeout * 2)) / (N / 2)}

    return res


# Table 3
table_dfs = [dfs[1]['k']['d'], dfs[1]['k']['l'], dfs[1]['p']['b'], dfs[16]['k']['d'], dfs[16]['k']['l'], dfs[16]['p']['b']]
table = pd.DataFrame({'Solver': ['k-PalRUP 1 node (blind)', 'k-PalRUP 1 node (elaborated)', 'p-PalRUP 1 node (heterogeneous)', 'k-PalRUP 16 node (blind)', 'k-PalRUP 16 node (elaborated)','p-PalRUP 16 node (heterogeneous)']})
table['#'] = [ len(df[df['palrup_bytes'].notnull()]) for df in table_dfs ]
table['p10'] = [ round(stats.quantiles(df[df['palrup_bytes'].notnull()]['palrup_bytes'], n=10)[0] / (1024**3), 3) for df in table_dfs ]
table['median'] = [ round(stats.median(df[df['palrup_bytes'].notnull()]['palrup_bytes']) / (1024**3), 1) for df in table_dfs ]
table['mean'] = [ round(stats.mean(df[df['palrup_bytes'].notnull()]['palrup_bytes']) / (1024**3), 1) for df in table_dfs ]
table['p90'] = [ round(stats.quantiles(df[df['palrup_bytes'].notnull()]['palrup_bytes'], n=10)[-1] / (1024**3), 1) for df in table_dfs ]
table['max'] = [ round(max(df[df['palrup_bytes'].notnull()]['palrup_bytes']) / (1024**3), 1) for df in table_dfs ]
print('Table 3:')
print(table.astype(str).to_latex())

# Fig. 8 left
df1 = dfs[1]['k']['s'][['instance_id', 'name', 'result', 'runtime_solve']].rename(columns={'runtime_solve': 'runtime_logging'})
df16 = dfs[16]['k']['s'][['instance_id', 'name', 'result', 'runtime_solve']].rename(columns={'runtime_solve': 'runtime_logging'})

df1 = df1.merge(baseline_1, on=['instance_id', 'name', 'result'])
df16 = df16.merge(baseline_16, on=['instance_id', 'name', 'result'])

df1 = df1[df1['result'].notnull()]
df16 = df16[df16['result'].notnull()]

df1['abs_overhead'] = [ x-y for x,y in zip(df1['runtime_logging'], df1['runtime_solve']) ]
df16['abs_overhead'] = [ x-y for x,y in zip(df16['runtime_logging'], df16['runtime_solve']) ]

plots.plot_tight_square(dfs=[df1[df1['abs_overhead'] > 0], df16[df16['abs_overhead'] > 0]],
             labels=['k-PalRUP-1', 'k-PalRUP-16'],
             colors=['tab:orange', 'tab:blue'],
             marks=['.', '+'],
             xaxis='runtime_solve',
             yaxis='abs_overhead',
             xlabel='Solving time in s',
             ylabel='Logging overhead in s',
             xticks=[10**-3, 10**-2, 10**-1, 1, 10**1, 10**2],
             legend_outside=False,
             filename='pos_abs_overheads.pdf')

# Fig 8 right

tmp1 = dfs[1]['k']['c'][['instance_id', 'name', 'runtime_check']].rename(columns={'runtime_check': 'runtime_check_1node'})
tmp2 = dfs[16]['k']['c'][['instance_id', 'name', 'runtime_check']].rename(columns={'runtime_check': 'runtime_check_16node'})
df = tmp1.merge(tmp2, on=['instance_id', 'name'])
plots.plot_tight_square(dfs=[df],
                  labels=['k-PalRUP-c'],
                  colors=['tab:blue'],
                  marks=['.'],
                  xaxis='runtime_check_1node',
                  yaxis='runtime_check_16node',
                  xlabel='Elaboration time on 1 node in s',
                  ylabel='Elaboration time on 16 nodes in s',
                  legend_outside=False,
                  filename='conv_times.pdf')

# Fig.9 left (plot)
plots.plot_CDF(dfs=[baseline_16, dfs[16]['p']['s'], dfs[16]['k']['s'], baseline_1, dfs[1]['p']['s'], dfs[1]['k']['s']],
               labels=['MallobSat-16', 'p-PalRUP-16', 'k-PalRUP-16', 'MallobSat-1', 'p-PalRUP-1', 'k-PalRUP-1'],
               line_styles=[':', '--', '-'],
               colors=['tab:brown', 'tab:red', 'tab:orange', 'tab:purple', 'darkblue', 'tab:blue'],
               xlim=300,
               ylim=400,
               figsize=[2.8, 3],
               square=False,
               show=SHOW,
               filename='fullsolvingcdf-drup.pdf')

gm_1 = baseline_1.rename(columns={'runtime_solve': 'runtime_baseline'}).merge(dfs[1]['k']['s'].rename(columns={'runtime_solve': 'runtime_logging'}), on=['instance_id', 'name', 'result'])
gm_1 = gm_1[gm_1['result'].notnull()]
gm_16 = baseline_16.rename(columns={'runtime_solve': 'runtime_baseline'}).merge(dfs[16]['k']['s'].rename(columns={'runtime_solve': 'runtime_logging'}), on=['instance_id', 'name', 'result'])
gm_16 = gm_16[gm_16['result'].notnull()]
print('gm proof logging overhead 1 node:',
      stats.geometric_mean([ x/y for x,y in zip(gm_1['runtime_logging'], gm_1['runtime_baseline']) ]))
print('gm proof logging overhead 16 node:',
      stats.geometric_mean([ x/y for x,y in zip(gm_16['runtime_logging'], gm_16['runtime_baseline']) ]))
gm_1 = gm_1[gm_1['runtime_logging'] > 1]
gm_16 = gm_16[gm_16['runtime_logging'] > 1]
print('gm proof logging overhead 1 node > 1s:',
      stats.geometric_mean([ x/y for x,y in zip(gm_1['runtime_logging'], gm_1['runtime_baseline']) ]))
print('gm proof logging overhead 16 node > 1s:',
      stats.geometric_mean([ x/y for x,y in zip(gm_16['runtime_logging'], gm_16['runtime_baseline']) ]))
gm_1 = gm_1[gm_1['runtime_logging'] > 2]
gm_16 = gm_16[gm_16['runtime_logging'] > 2]
print('gm proof logging overhead 1 node > 2s:',
      stats.geometric_mean([ x/y for x,y in zip(gm_1['runtime_logging'], gm_1['runtime_baseline']) ]))
print('gm proof logging overhead 16 node > 2s:',
      stats.geometric_mean([ x/y for x,y in zip(gm_16['runtime_logging'], gm_16['runtime_baseline']) ]))
gm_1 = gm_1[gm_1['runtime_logging'] > 10]
gm_16 = gm_16[gm_16['runtime_logging'] > 10]
print('gm proof logging overhead 1 node > 10s:',
      stats.geometric_mean([ x/y for x,y in zip(gm_1['runtime_logging'], gm_1['runtime_baseline']) ]))
print('gm proof logging overhead 16 node > 10s:',
      stats.geometric_mean([ x/y for x,y in zip(gm_16['runtime_logging'], gm_16['runtime_baseline']) ]))
print()

# Fig. 9 right (table)
table_dfs = [baseline_1, dfs[1]['k']['s'], dfs[1]['p']['s'], baseline_16, dfs[16]['k']['s'], dfs[16]['p']['s']]
table = pd.DataFrame({'Setup': ['1x48']*3 + ['16x48']*3,
                      'Solver': ['MallobSat', 'k-PalRUP', 'p-PalRUP']*2})
table['ALL #'] = [ len(df[df['result'].notnull()]) for df in table_dfs ]
table['ALL PAR'] = [ round(par2(df)['ALL'], 1) for df in table_dfs ]
table['SAT #'] = [ len(df[df['result'] == 'SATISFIABLE']) for df in table_dfs ]
table['SAT PAR'] = [ round(par2(df)['SAT'], 1) for df in table_dfs ]
table['UNSAT #'] = [ len(df[df['result'] == 'UNSATISFIABLE']) for df in table_dfs ]
table['UNSAT PAR'] = [ round(par2(df)['UNSAT'], 1) for df in table_dfs ]
print('Table in Fig. 8:')
print(table.astype(str).to_latex())

# Fig. 10 (a)
dfs_filtered_1node_k  = [ df[df['success_palrup'] ==  True] for df in [dfs[1]['k']['d']] ]
dfs_filtered_1node_k += [ df[df['success_palrup'] != False] for df in [dfs[1]['k']['c']] ]
dfs_filtered_1node_k += [ df[df['success_palrup'] ==  True] for df in [dfs[1]['k']['D']] ]
dfs_filtered_1node_k += [ df[df['success_palrup'] ==  True] for df in [dfs[1]['k']['l']] ]
plots.plot_tight_square(dfs=dfs_filtered_1node_k,
                        labels=['k-PalRUP-d', 'k-PalRUP-c', 'k-PalRUP-D', 'k-PalRUP-l'],
                        marks=['.', '*', '+', '.'],
                        colors=['tab:blue', 'tab:cyan', 'tab:orange', 'black', 'tab:red'],
                        title='',
                        legend_outside=False,
                        show=SHOW,
                        filename='square_plot_1node_kissat.pdf')

# Fig. 10 (b)
dfs_filtered_16node_k  = [ df[df['success_palrup'] ==  True] for df in [dfs[16]['k']['d']] ]
dfs_filtered_16node_k += [ df[df['success_palrup'] != False] for df in [dfs[16]['k']['c']] ]
dfs_filtered_16node_k += [ df[df['success_palrup'] ==  True] for df in [dfs[16]['k']['D']] ]
dfs_filtered_16node_k += [ df[df['success_palrup'] ==  True] for df in [dfs[16]['k']['l']] ]
plots.plot_tight_square(dfs=dfs_filtered_16node_k,
                        labels=['k-PalRUP-d', 'k-PalRUP-c', 'k-PalRUP-D', 'k-PalRUP-l'],
                        marks=['.', '*', '+', '.'],
                        colors=['tab:blue', 'tab:cyan', 'tab:orange', 'black', 'tab:red'],
                        title='',
                        legend_outside=False,
                        show=SHOW,
                        filename='square_plot_16node_kissat.pdf')

# Fig. 10 (c)
dfs_filtered_1node_p  = [ df[df['success_palrup'] == True] for df in [dfs[1]['p']['b']] ]
dfs_filtered_16node_p  = [ df[df['success_palrup'] == True] for df in [dfs[16]['p']['b']] ]
plots.plot_tight_square(dfs=dfs_filtered_1node_p + dfs_filtered_16node_p,
                        labels=['p-PalRUP-1', 'p-PalRUP-16'],
                        marks=['.', '+'],
                        colors=['tab:blue', 'tab:orange'],
                        title='',
                        legend_outside=False,
                        show=SHOW,
                        filename='square_plot_portfolio.pdf')

# Table 4
table = pd.DataFrame({'Mode': ['d/b', 'c', 'D', 'l']})
table['1x48 k-PalRUP'] = [ round(stats.geometric_mean([ x/y for x,y in zip(df['runtime_check'], df['runtime_solve']) ]), 2) for df in dfs_filtered_1node_k ]
table['1x48 p-PalRUP'] = [ round(stats.geometric_mean([ x/y for x,y in zip(df['runtime_check'], df['runtime_solve']) ]), 2) for df in dfs_filtered_1node_p ] + (['-'] * 3)
table['16x48 k-PalRUP'] = [ round(stats.geometric_mean([ x/y for x,y in zip(df['runtime_check'], df['runtime_solve']) ]), 2) for df in dfs_filtered_16node_k ]
table['16x48 p-PalRUP'] = [ round(stats.geometric_mean([ x/y for x,y in zip(df['runtime_check'], df['runtime_solve']) ]), 2) for df in dfs_filtered_16node_p ] + (['-'] * 3)
print('Table 4:')
print(table.transpose().astype(str).to_latex())

tmp = dfs_filtered_16node_k[3]
tmp = tmp[tmp['runtime_solve'] > 1]
print('gm runtime l 16x48 k-PalRUP > 1s :', round(stats.geometric_mean([ x/y for x,y in zip(tmp['runtime_check'], tmp['runtime_solve']) ]), 2))
tmp = tmp[tmp['runtime_solve'] > 10]
print('gm runtime l 16x48 k-PalRUP > 10s:', round(stats.geometric_mean([ x/y for x,y in zip(tmp['runtime_check'], tmp['runtime_solve']) ]), 2))


# Fig. 11
drup_e2e_1node = dfs[1]['k']['d'][['instance_id', 'name', 'runtime_solve', 'runtime_check']]
drup_e2e_1node['runtime_end2end'] = [ x+y for x,y in zip(drup_e2e_1node['runtime_solve'], drup_e2e_1node['runtime_check']) ]

conv_e2e_1node = dfs[1]['k']['l'][['instance_id', 'name', 'runtime_solve', 'runtime_check']].rename(columns={'runtime_check': 'runtime_check_l'})
conv_e2e_1node = conv_e2e_1node.merge(dfs[1]['k']['c'][['instance_id', 'name', 'runtime_solve', 'runtime_check']].rename(columns={'runtime_check': 'runtime_check_c'}))
conv_e2e_1node['runtime_end2end'] = [ x+y+z for x,y,z in zip(conv_e2e_1node['runtime_solve'], conv_e2e_1node['runtime_check_c'], conv_e2e_1node['runtime_check_l']) ]

drup_e2e_16node = dfs[16]['k']['d'][['instance_id', 'name', 'runtime_solve', 'runtime_check']]
drup_e2e_16node['runtime_end2end'] = [ x+y for x,y in zip(drup_e2e_16node['runtime_solve'], drup_e2e_16node['runtime_check']) ]

conv_e2e_16node = dfs[16]['k']['l'][['instance_id', 'name', 'runtime_solve', 'runtime_check']].rename(columns={'runtime_check': 'runtime_check_l'})
conv_e2e_16node = conv_e2e_16node.merge(dfs[16]['k']['c'][['instance_id', 'name', 'runtime_solve', 'runtime_check']].rename(columns={'runtime_check': 'runtime_check_c'}))
conv_e2e_16node['runtime_end2end'] = [ x+y+z for x,y,z in zip(conv_e2e_16node['runtime_solve'], conv_e2e_16node['runtime_check_c'], conv_e2e_16node['runtime_check_l']) ]

e2e_palrup_1 = palrup_1[palrup_1['runtime_check'].notnull() & palrup_1['runtime_solve'].notnull()]
e2e_palrup_1['runtime_end2end'] = [ s + c for s, c in zip(e2e_palrup_1['runtime_solve'], e2e_palrup_1['runtime_check']) ]

e2e_palrup_16 = palrup_16[palrup_16['runtime_check'].notnull() & palrup_16['runtime_solve'].notnull()]
e2e_palrup_16['runtime_end2end'] = [ s + c for s, c in zip(e2e_palrup_16['runtime_solve'], e2e_palrup_16['runtime_check']) ]

plots.plot_CDF(dfs=[drup_e2e_16node, conv_e2e_16node, e2e_palrup_16, drup_e2e_1node, conv_e2e_1node, e2e_palrup_1],
               labels=['blind-PalRUP-16', 'elab-PalRUP-16', 'PalRUP-16', 'blind-PalRUP-1', 'elab-PalRUP-1', 'PalRUP-1'],
               column_to_plot='runtime_end2end',
               line_styles=['-', '--', ':', '-', '--', '-.'],
               colors=['tab:orange', 'tab:red', 'tab:brown', 'tab:blue', 'tab:cyan', 'tab:purple'],
               xlim=900,
               xtick_distance=120,
               timeout_pos=300,
               filename='end2end_runtimes_drup.pdf')

drup_e2e_1node_sat = dfs[1]['k']['s'][dfs[1]['k']['s']['result'] == 'SATISFIABLE']
drup_e2e_1node_sat['runtime_end2end'] = drup_e2e_1node_sat['runtime_solve']
drup_e2e_1node_sat = drup_e2e_1node_sat.merge(drup_e2e_1node, on=['instance_id', 'name', 'runtime_solve', 'runtime_end2end'], how='outer')

conv_e2e_1node_sat = dfs[1]['k']['s'][dfs[1]['k']['s']['result'] == 'SATISFIABLE']
conv_e2e_1node_sat['runtime_end2end'] = conv_e2e_1node_sat['runtime_solve']
conv_e2e_1node_sat = conv_e2e_1node_sat.merge(conv_e2e_1node, on=['instance_id', 'name', 'runtime_solve', 'runtime_end2end'], how='outer')

drup_e2e_16node_sat = dfs[16]['k']['s'][dfs[16]['k']['s']['result'] == 'SATISFIABLE']
drup_e2e_16node_sat['runtime_end2end'] = drup_e2e_16node_sat['runtime_solve']
drup_e2e_16node_sat = drup_e2e_16node_sat.merge(drup_e2e_16node, on=['instance_id', 'name', 'runtime_solve', 'runtime_end2end'], how='outer')

conv_e2e_16node_sat = dfs[16]['k']['s'][dfs[16]['k']['s']['result'] == 'SATISFIABLE']
conv_e2e_16node_sat['runtime_end2end'] = conv_e2e_16node_sat['runtime_solve']
conv_e2e_16node_sat = conv_e2e_16node_sat.merge(conv_e2e_16node, on=['instance_id', 'name', 'runtime_solve', 'runtime_end2end'], how='outer')

e2e_palrup_1_sat = palrup_1[palrup_1['result'] == 'SATISFIABLE']
e2e_palrup_1_sat['runtime_end2end'] = e2e_palrup_1_sat['runtime_solve']
e2e_palrup_1_sat = e2e_palrup_1_sat.merge(e2e_palrup_1, on=['name', 'runtime_end2end'], how='outer')

e2e_palrup_16_sat = palrup_16[palrup_16['result'] == 'SATISFIABLE']
e2e_palrup_16_sat['runtime_end2end'] = e2e_palrup_16_sat['runtime_solve']
e2e_palrup_16_sat = e2e_palrup_16_sat.merge(e2e_palrup_16, on=['name', 'runtime_end2end'], how='outer')

plots.plot_CDF(dfs=[drup_e2e_16node_sat, conv_e2e_16node_sat, e2e_palrup_16_sat, drup_e2e_1node_sat, conv_e2e_1node_sat, e2e_palrup_1_sat],
               labels=['blind-PalRUP-16', 'elab-PalRUP-16', 'PalRUP-16', 'blind-PalRUP-1', 'elab-PalRUP-1', 'PalRUP-1'],
               column_to_plot='runtime_end2end',
               line_styles=['-', '--', ':', '-', '--', '-.'],
               colors=['tab:orange', 'tab:red', 'tab:brown', 'tab:blue', 'tab:cyan', 'tab:purple'],
               xlim=900,
               xtick_distance=120,
               timeout_pos=300,
               filename='end2end_runtimes_drup_with_sat.pdf')
