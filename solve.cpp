#include "solve.h"
#include "data.h"
#include "cutter.h"
#include "platefiller.h"
#include <iostream>
#include <execution>
#include <algorithm>

void Solver::set_waste(int node_id)
{
    Node node = _s.nodes[node_id];

    if(node.children.empty())
    {
        if(node.type == -2)
        {
            _s.nodes[node_id].type = -1;
        }
    }
    else
    {
        for( auto n_id : node.children )
        {
            set_waste(n_id);
        }

        if(node.cut%2 == 0)
        {
            int begin = _s.nodes[node.children.back()].x+_s.nodes[node.children.back()].w;
            int end = node.x + node.w;

            if(begin < end)
            {
                _s.add_node(node.plate_id,begin,node.y,end-begin,node.h,-1,node.cut+1,node.node_id,false);
            }
        }
        else
        {
            int begin = _s.nodes[node.children.back()].y+_s.nodes[node.children.back()].h;
            int end = node.y + node.h;

            if(begin < end)
            {
                _s.add_node(node.plate_id,node.x,begin,node.w,end-begin,-1,node.cut+1,node.node_id,false);
            }
        }
    }
}


void Solver::solve()
{
    int items_placed = 0;

    for(auto& bin: _bins)
    {
        // add root node
        _s.add_node(
                    bin.id,
                    0,
                    0,
                    bin.w,
                    bin.h,
                    -2,
                    0,
                    -1,
                    true
                );
        
        std::vector<Solution> solutions(_fillers.size(),_s);
        std::vector<Batch> batches(_fillers.size(),_batch);
        std::vector<int> items_placed_vec(_fillers.size(),items_placed);
        
        std::vector<PlateFiller> fillers;
        fillers.reserve(_fillers.size());

        for(size_t i = 0; i < _fillers.size(); ++i)
        {
            fillers.emplace_back(_fillers[i],bin,solutions[i],batches[i],items_placed_vec[i]);
        }

        std::vector<int> values(_fillers.size());

        std::for_each(
            std::execution::par,
            fillers.begin(),
            fillers.end(),
            [&](PlateFiller& filler)
            {
                size_t i = &filler - fillers.data();
                std::cout << "Start filling up plate " << bin.id << " with: " << _fillers[i] << "\n";
                values[i] = filler.fill();
            }
        );
        
        auto max_it = std::max_element(values.begin(), values.end());
        size_t max_id = std::distance(values.begin(), max_it);

        _batch = batches[max_id];
        _s = solutions[max_id];
        items_placed = items_placed_vec[max_id];

        bool finished = true;

        for(auto& stack : _batch.stacks)
        {
            if(stack.at < stack.item_ids.size())
            {
                finished = false;
            }

            stack.can_cut = true;
            stack.prev_item = -1;
        }

        if(finished)
        {
            break;
        }
    }

    for(auto root : _s.roots) set_waste(root);

    if( _s.nodes[_s.nodes[_s.roots.back()].children.back()].type == -1 )
    {
        _s.nodes[_s.nodes[_s.roots.back()].children.back()].type = -3;
    }
}