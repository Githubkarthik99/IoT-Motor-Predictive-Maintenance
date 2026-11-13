import os

# 400Hz * 10 seconds = 4000 rows per chunk
lines_per_chunk = 4000  
files = ['off.csv', 'normal.csv', 'misaligned.csv']

for file in files:
    if not os.path.exists(file): 
        continue
        
    with open(file, 'r') as f:
        lines = f.readlines()
    
    header = lines[0]
    data = lines[1:]
    
    # Chop into chunks and write new files
    for i in range(0, len(data), lines_per_chunk):
        chunk = data[i:i + lines_per_chunk]
        
        # Only save perfect 10-second chunks, drop weird remainders
        if len(chunk) == lines_per_chunk: 
            prefix = file.split('.')[0]
            chunk_index = i // lines_per_chunk
            
            with open(f"{prefix}_{chunk_index}.csv", 'w') as out:
                out.write(header)
                out.writelines(chunk)
                
    print(f"Chopped {file} into perfect 10-second chunks.")
